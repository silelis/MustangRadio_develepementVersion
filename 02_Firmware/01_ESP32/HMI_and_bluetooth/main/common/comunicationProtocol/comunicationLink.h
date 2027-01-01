/*
 * comunicationLink.h
 *
 * Wspólny (STM32 i ESP32) opis mechanizmu łącza STM32 <-> ESP32:
 * synchronizacja (SYNC) i keep-alive. Kod mechanizmu jest w osobnych
 * klasach łącza po obu stronach:
 *  - STM32: esp32Link  (Core/Inc|Src/SileliS_code/comunication_esp32Link.h/.cpp)
 *  - ESP32: stm32Link  (main/i2c_engine/i2c_link_stm32.h/.cpp)
 * Format ramek (i2cFrame_system, SYSTEM_I2C_*) - comunicationProtocol.h.
 */

#ifndef COMUNICATION_LINK_H_
#define COMUNICATION_LINK_H_

#define I2C_LINK_UP_BIT		(1 << 0)	//bit grupy zdarzeń linkEvents klasy łącza (esp32Link / stm32Link): łącze UP (DOWN = bit skasowany)
#define I2C_LINK_CRC_ERRORS_TO_DOWN	7	//S4b3b: tyle ramek z błędnym CRC Z RZĘDU (od drugiej strony) -> łącze DOWN po stronie, która je wykryła (wspólne dla STM32 i ESP32); każdy błąd logowany; poprawna ramka zeruje licznik
//CZASY WYKRYWANIA UTRATY ŁĄCZA - jedno miejsce dla obu układów (D3: dawniej osobno w STM32 i ESP32, więc mogły się rozjechać)
#define I2C_LINK_SYNC_PERIOD_MS				1000	//[ms] okres nadzoru łącza w STM32 (task i2cLink): łącze DOWN -> SYNC, UP -> KEEPALIVE; musi być dłuższy niż ESP32_I2C_TX_TIMEOUT_MS
#define I2C_LINK_KEEPALIVE_MISSES_TO_DOWN	5		//STM32: ile KEEPALIVE z rzędu bez KEEPALIVE_ACK -> łącze DOWN
#define I2C_LINK_KEEPALIVE_TIMEOUT_MS		(I2C_LINK_SYNC_PERIOD_MS * I2C_LINK_KEEPALIVE_MISSES_TO_DOWN)	//[ms] ESP32: brak SYNC / KEEPALIVE od STM32 przez ten czas -> łącze DOWN (tyle samo, co po stronie STM32)

/*===============================================================
 * ŁĄCZE STM32 <-> ESP32 - SYNCHRONIZACJA (SYNC) I KEEP-ALIVE
 * (plan i ustalenia: KONTEKST_I2C.md, sekcja BIEŻĄCE)
 *===============================================================
 * 0. PODZIAŁ KODU: TRANSPORT I ŁĄCZE
 *  - Klasy I2C (transport) - STM32 esp32_i2cComunicationDriver,
 *    ESP32 i2cEngin_slave: wysyłka i odbiór ramek (DMA / FIFO, INT),
 *    zwalnianie pData. O łączu wiedzą tylko tyle, że:
 *     - w bramce (jedno miejsce na kierunek) pytają klasę łącza
 *       isUp() i w DOWN przepuszczają tylko ramki SYSTEM (pkt 6),
 *     - błąd transportu zgłaszają klasie łącza (STM32 setDown(),
 *       ESP32 licznik błędów wysyłki),
 *     - ramki SYSTEM oddają parserowi łącza (SystemFrameParser).
 *  - Klasy łącza - STM32 esp32Link, ESP32 stm32Link: cały stan łącza
 *    (struktura i2cLinkControl: boot ID obu stron, grupa zdarzeń z
 *    bitem I2C_LINK_UP_BIT, liczniki), maszyna stanów DOWN/UP, ramki
 *    SYNC / KEEPALIVE i odpowiedzi, wykrywanie restartu drugiej strony,
 *    logi łącza. Ramki SYSTEM wysyłają przez kolejkę TX transportu,
 *    jak każdą inną ramkę.
 *  Obiekt łącza i obiekt I2C znają się przez wskaźniki (bez wspólnych
 *  zmiennych). Tworzenie: STM32 initTaskFunctions() (tasksFunctions.cpp),
 *  ESP32 i2cSlaveInit / tasksFunctions.cpp - zawsze PRZED taskami I2C.
 *
 * 1. CEL
 *  Po zmianie na jedną ramkę 32 B (ESP32 -> STM32) nie ma już faz
 *  transmisji, które mogłyby się rozjechać. Do rozstrzygnięcia
 *  zostają dwie rzeczy: czy druga strona żyje oraz czy się nie
 *  zrestartowała (wtedy nie pamięta stanu: diody, silnik, BT).
 *  Wymagania: start obu procesorów w dowolnej kolejności, odporność
 *  STM32 na zakłócenia I2C/INT przy restarcie i programowaniu ESP32,
 *  wykrywanie restartu / zawieszenia każdej ze stron.
 *
 * 2. ROLE
 *  - STM32 (master I2C) ZAWSZE inicjuje: wysyła SYNC i KEEPALIVE
 *    zapisem I2C - może to zrobić w każdej chwili.
 *  - ESP32 (slave) tylko odpowiada: SYNC_ACK / KEEPALIVE_ACK idą
 *    zwykłą drogą ESP32 -> STM32 (impuls INT + odczyt ramki 32 B).
 *    ESP32 nigdy sam nie zaczyna synchronizacji - dlatego nie ma
 *    ryzyka, że pierwszy impuls INT ESP32 trafi w moment, w którym
 *    STM32 jeszcze nie czyta (dawny panic startu z BT).
 *
 * 3. RAMKI (grupa I2C_COMMAND_GROUP_SYSTEM, i2cFrame_system, pole
 *    systemUnion.linkData; wszystkie tej samej długości)
 *  - SYNC          STM32 -> ESP32  "zacznijmy sesję od nowa"
 *  - SYNC_ACK      ESP32 -> STM32  odpowiedź na SYNC
 *  - KEEPALIVE     STM32 -> ESP32  "czy żyjesz" (co 1 s, gdy UP)
 *  - KEEPALIVE_ACK ESP32 -> STM32  odpowiedź na KEEPALIVE
 *  linkData.senderBootId - boot ID nadawcy,
 *  linkData.echoBootId   - w *_ACK: senderBootId z ramki, na którą
 *    to odpowiedź; w SYNC/KEEPALIVE: ostatni znany boot ID ESP32.
 *    Dzięki echo STM32 odrzuca odpowiedzi z poprzedniej sesji
 *    (np. SYNC_ACK na SYNC wysłany przed restartem STM32).
 *  Zła długość / nieznana podkomenda ramki SYSTEM - log i odrzucenie
 *  u odbiorcy (bez assert).
 *
 * 4. BOOT ID
 *  Losowe 16 bit wybierane przy każdym starcie (STM32: sprzętowy RNG,
 *  przy błędzie RNG licznik SysTick; ESP32: esp_random()). 0 znaczy
 *  "nieznany" i nigdy nie jest używane jako boot ID. Inny boot ID
 *  drugiej strony niż zapamiętany = druga strona się zrestartowała.
 *
 * 5. STAN ŁĄCZA: DOWN / UP (bit I2C_LINK_UP_BIT grupy zdarzeń w
 *    obiekcie łącza po obu stronach)
 *  STM32 (esp32Link; task i2cLink co I2C_LINK_SYNC_PERIOD_MS = 1 s
 *  wywołuje esp32Link::supervise()):
 *   - start: DOWN.
 *   - DOWN: wysyła SYNC co 1 s.
 *   - SYNC_ACK z echoBootId == własny boot ID: zapamiętuje boot ID
 *     ESP32, przechodzi w UP i zleca odtworzenie stanu bieżącego
 *     urządzenia w ESP32 (pkt 7).
 *   - UP: wysyła KEEPALIVE co 1 s; każdy wysłany KEEPALIVE zwiększa
 *     licznik braków, poprawny KEEPALIVE_ACK go zeruje.
 *   - I2C_LINK_KEEPALIVE_MISSES_TO_DOWN (5) braków z rzędu -> DOWN
 *     (ESP32 zawieszony lub odłączony, ~5 s).
 *   - KEEPALIVE_ACK z INNYM boot ID ESP32 -> DOWN (ESP32 się
 *     zrestartował - np. czysty reset bez zakłóceń na INT).
 *   - błąd transportu: NACK przy zapisie lub odczycie, śmieci zamiast
 *     ramki (zła długość) -> transport woła esp32Link::setDown()
 *     (ESP32 restartuje się / programowany).
 *   - I2C_LINK_CRC_ERRORS_TO_DOWN (7) ramek od ESP32 z błędnym CRC z
 *     rzędu -> DOWN ("CRC errors from ESP32"; esp32Link::reportRxCrcError,
 *     każdy błąd logowany; poprawna ramka zeruje licznik).
 *   - po DOWN: następny SYNC najpóźniej po 1 s; ESP32 odpowie, gdy
 *     wstanie -> UP + odtworzenie stanu.
 *  ESP32 (stm32Link):
 *   - start: DOWN; start BT czeka na UP (stm32Link::waitForUp w
 *     app_main).
 *   - SYNC: zapamiętuje boot ID STM32 (inny niż zapamiętany = STM32
 *     się zrestartował), odpowiada SYNC_ACK; w UP przechodzi dopiero,
 *     gdy STM32 ODCZYTA SYNC_ACK (S4b3a - łącze działa w obie strony).
 *   - I2C_LINK_TX_ERRORS_TO_DOWN (7) błędów / timeoutów wysyłki do
 *     STM32 z rzędu -> DOWN ("STM32 not reading ESP32 frames"; KEEPALIVE
 *     dochodzi, ale STM32 nie czyta ramek ESP32) -> resync jak wyżej.
 *   - I2C_LINK_CRC_ERRORS_TO_DOWN (7) ramek od STM32 z błędnym CRC z
 *     rzędu -> DOWN ("CRC errors from STM32"; stm32Link::reportRxCrcError,
 *     każdy błąd logowany; zamiast dawnego assert -> restart ESP32).
 *   - KEEPALIVE: odpowiada KEEPALIVE_ACK (z własnym boot ID) - przy
 *     UP i po starcie ESP32; w DOWN po utracie łącza NIE odpowiada:
 *     STM32 (np. wznowiony po zatrzymaniu, dla niego łącze UP) po
 *     5 brakach przejdzie w DOWN i wyśle SYNC -> UP + ReturnInit.
 *   - brak SYNC / KEEPALIVE przez I2C_LINK_KEEPALIVE_TIMEOUT_MS (5 s,
 *     sprawdza downLedsTask w stm32Link) -> DOWN: bramka odrzuca klawisze, długie
 *     POWER -> lokalny power off (powerOff.cpp, MCP23008 GP1) - tylko
 *     na żądanie użytkownika, ESP32 nigdy nie wyłącza się sam;
 *     od razu high-Z pinów I2S (ochrona szyny I2S -> DAC; BT Off -
 *     wątek BT); karuzela na diodach (stm32Link::downLedsTask, co
 *     I2C_LINK_DOWN_CAROUSEL_STEP_MS): source / equaliser zgaszone,
 *     error R -> G -> B -> biały - przy każdym DOWN, także od startu
 *     ESP32 do pierwszego SYNC; po UP diody zapala ReturnInit ze STM32.
 *     SYNC od STM32 -> UP.
 *
 * 6. CO SIĘ DZIEJE W STANIE DOWN
 *  - Taski I2C działają dalej (inaczej łącze nie mogłoby wrócić).
 *  - Bramki (po jednej na kierunek i stronę, w klasach transportu):
 *    przechodzą tylko ramki SYSTEM. STM32: masterTransmitData()
 *    (wysyłka) i parseReceivedData() (odbiór); ESP32:
 *    i2cSendDataToTransisionQueue() (wkładanie do kolejki TX) ORAZ
 *    i2cSlaveTransmit() (wyjmowanie z kolejki - ramki włożone jeszcze
 *    przy UP nie blokują SYNC_ACK timeoutami i nie docierają do STM32
 *    jako "spóźnione" klawisze po powrocie łącza). Odrzucona ramka NIE
 *    jest kolejkowana na później - stan (diody, silnik, BT) jest
 *    odtwarzany w całości po UP, więc stare ramki nie są potrzebne.
 *  - pData odrzuconych ramek (bez wycieków, bez podwójnego zwolnienia):
 *      STM32 bramka TX / NACK zapisu   -> task TX (jak po wysyłce),
 *      STM32 błąd odczytu / śmieci     -> masterReceiveData() od razu,
 *      STM32 bramka RX                 -> task parsera (jak zawsze),
 *      ESP32 bramka TX                 -> i2cSendDataToTransisionQueue(),
 *      ESP32 timeout wysyłki           -> i2cSlaveTransmit (+ czyszczenie TX FIFO),
 *      pełna kolejka (obie strony)     -> QueueSend.
 *  - STM32 przy przejściu w DOWN kasuje zaległe impulsy INT (semafor
 *    zliczający transportu, esp32_i2cComunicationDriver::
 *    discardPendingInterruptRequests()) - to zwykle zakłócenia z
 *    restartu ESP32.
 *
 * 7. ODTWORZENIE STANU PO UP (STM32)
 *  Przy każdym przejściu w UP (także pierwszym po starcie)
 *  esp32Link::handleSyncAck() (task parsera) wkłada do kolejki
 *  klawiszy menu klawisz WIRTUALNY ESP32_LINK_RESTORED_VIRTUAL_KEYBOARD (kod
 *  HMI_INPUT_VIRTUAL 'N', parserFunction::esp32LinkUpToRadioMenu).
 *  Task menu wykonuje go jak każdy klawisz - w swoim wątku, po
 *  klawiszach już czekających - i woła ReturnInit bieżącego
 *  urządzenia (audio albo peryferium): klawisze, silnik, diody trafiają
 *  do ESP32 od nowa, bez ponownej inicjalizacji urządzenia. Stan menu
 *  zmienia tylko task menu - brak mutexu i wyścigów.
 *
 * 8. SCENARIUSZE (kto wykrywa, po jakim czasie)
 *  - start obu / STM32 pierwszy / ESP32 pierwszy: STM32 wysyła SYNC
 *    co 1 s, aż ESP32 odpowie -> UP po obu stronach, odtworzenie stanu.
 *  - restart STM32: nowy boot ID w SYNC - ESP32 loguje restart
 *    (krok S4b: migawka stanu BT); STM32 startuje od DOWN.
 *  - czysty restart ESP32: najbliższy KEEPALIVE_ACK ma nowy boot ID
 *    (<= ~1 s) -> DOWN -> SYNC -> UP -> odtworzenie stanu.
 *  - programowanie / restart ESP32 z zakłóceniami: NACK albo śmieci
 *    -> DOWN bez assert; SYNC co 1 s, aż ESP32 wstanie.
 *  - ESP32 zawieszony: 5 braków KEEPALIVE_ACK (~5 s) -> DOWN;
 *    STM32 po I2C_LINK_DOWN_TO_POWER_OFF_MS (30 s) nieprzerwanego DOWN
 *    (esp32Link::checkDownTooLong): Debug (#ifdef DEBUG) - tylko log;
 *    Release - klawisz wirtualny ESP32_LINK_LOST_POWER_OFF_VIRTUAL_KEYBOARD -> task menu
 *    -> radioPowerOff() (PA0). Bez resetów MCU (decyzja 2026-12-07) -
 *    synchronizacja wystarcza.
 *  - STM32 zatrzymany i wznowiony (debugger, chwilowe zawieszenie):
 *    ESP32 po 5 s -> DOWN; STM32 po wznowieniu wysyła KEEPALIVE, ESP32
 *    nie odpowiada -> STM32 po 5 brakach DOWN -> SYNC -> UP po obu
 *    stronach + ReturnInit (~6 s).
 *  - STM32 zawieszony / wyłączony: ESP32 po 5 s bez KEEPALIVE -> DOWN;
 *    długie POWER wyłącza radio przez MCP23008 GP1.
 *
 * 9. CZASY I STAŁE
 *  I2C_LINK_SYNC_PERIOD_MS - okres SYNC i
 *  KEEPALIVE; I2C_LINK_KEEPALIVE_MISSES_TO_DOWN - braki do DOWN;
 *  ESP32_I2C_TX_TIMEOUT_MS (500 ms) - czas, w którym STM32 musi
 *  odczytać ramkę ESP32 (w tym SYNC_ACK / KEEPALIVE_ACK); musi być
 *  krótszy niż I2C_LINK_SYNC_PERIOD_MS.
 *
 * 10. LOGI
 *  Pojedyncze KEEPALIVE / KEEPALIVE_ACK - bez logów po obu stronach
 *  (także bez linii DIAG ESP32). Logowane: SYNC, SYNC_ACK, zmiany
 *  stanu (link UP / link DOWN z przyczyną), restart drugiej strony,
 *  brak odpowiedzi na KEEPALIVE ("KEEPALIVE_ACK missing (n/5)"),
 *  timeout wysyłki na ESP32 (w tym KEEPALIVE_ACK), każdy błąd CRC z
 *  licznikiem ("CRC error from ESP32 / STM32 (n in a row)").
 *===============================================================*/

#endif /* COMUNICATION_LINK_H_ */
