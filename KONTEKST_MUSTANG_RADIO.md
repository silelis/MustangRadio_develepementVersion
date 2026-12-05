# KONTEKST: Mustang Radio – ESP32 (HMI + Bluetooth) ↔ STM32 (radio, menu)

> **Dla Claude:** przeczytaj cały plik, zanim cokolwiek zrobisz. To przypomnienie: co jest do zrobienia, jakie są zasady pracy, a na końcu – co już zrobione (sekcja **ZROBIONE**).
> Numery linii są orientacyjne – przed każdą zmianą przeczytaj aktualny plik.
> Stan na: **2026-12-05** (dopisana sekcja „OBSŁUGA BŁĘDÓW I2C”; krok 4 – jedna ramka 32 B – zrobiony na gałęzi `poprawa-i2c`, test 2026-12-05: komunikacja działa; linie `TEST kroku 4` usunięte; naprawione fałszywe przerwania przycisków GPIO36/39 przy włączonym BT; całość scalona do `main` jako GOLDEN SAMPLE; **synchronizacja łącza – krok S1 zrobiony i przetestowany**, następny S2). Poprzedni kontekst (`KONTEKST_I2C_ESP32_STM32.md`, szczegóły I2C, analizy, testy) jest w historii gita:
> `git show 887b0444:KONTEKST_I2C_ESP32_STM32.md`

---

## !!! PRIORYTET 1 – STM32: dioda statusu (`errorLed`) dla BT (kolejność zaakceptowana 2026-11-24)

Marker: `//#error Tutaj dać świecenie LED trzeciego` (zakomentowany przez użytkownika 2026-11-24) w `device_btAudio.cpp` ~94 (`case BT_SUBCOMMAND_STATE_CONNECTION`). Trzecia dioda (`ledsController::errorLed`) = od razu **dioda statusu**:
BT → stan połączenia; AM/FM/DAB → „Active antena”; SD/USB → „Media In” (komentarze w `radioMenuAudio*_ReturnInit`).
**Zasada (użytkownik 2026-11-24):** dioda statusu pokazuje stan TYLKO aktualnie granego źródła. Ramka stanu od urządzenia,
które nie jest aktywnym źródłem (np. BT połączony z telefonem, ale gra FM), zapisuje się do struktury, ale diody NIE zmienia.
Przy przełączeniu źródła dioda ustawiana od nowa wg stanu nowego źródła (`ReturnInit`/`Init`).
Do ustalenia przy kroku 5: skąd brać „aktywne źródło” – własna flaga w urządzeniu (obecny plan) czy bieżący węzeł audio w `radioMenu`.

**Kolejność tworzenia obiektów w `initTaskFunctions()` (`tasksFunctions.cpp`):** `pi2cMaster` (wcześniej, w `startUpTask_initTaskFunctions`) → `pESP32` → `pHmiLeds` → `pStepperMotor` → `pBtAudio` (dostanie `pHmiLeds`) → taski I2C (odbiór, nadawanie, `esp32IntReq`, parser) → `pRadioMenu` + jego taski.
Zasada: najpierw WSZYSTKIE obiekty urządzeń ESP32, potem taski, które z nich korzystają; przyszłe AM/FM/DAB/SD/USB – za BT. Bezpieczne, bo konstruktory `ledsController`, `StepperOptoPowerOFF`, `btAudioDevice` są pasywne (nic nie wysyłają, potrzebują tylko `pi2cMaster->getTransmitQueue()`). (Krok 1 – ta kolejność – ZROBIONY, patrz ZROBIONE.)

**Kroki (każdy osobno: diff w czacie → akceptacja):**
2. **NASTĘPNY:** mutex w `ledsController` – ustawienie diody + wysyłka chronione razem (menu i parser na jednym obiekcie). Nazwy wg zasady „Mutex” (patrz ZROBIONE – mutexy), np. `MutexTake/Give`. Wariant API do wyboru: A – publiczne take/give z timeoutem (rekomendacja), B – metody z mutexem w środku.
3. Timeout wysyłki diod jako parametr z wartością domyślną = dzisiejsza (menu bez zmian), parser woła z 0 (parser nie może czekać do 700 ms).
4. Konstruktor `btAudioDevice(btAudioState*, ledsController*)` + `assert` + wywołanie w `tasksFunctions.cpp`.
5. Flaga „BT aktywnym źródłem” w `btAudioDevice`: true w `radioMenuAudioBluetooth_Init`, false w `_DestroyInit` (inaczej DISCONNECTED po przejściu na FM zgasi „Active antena”).
6. `device_btAudio.cpp` ~94: gdy BT aktywny – dioda statusu wg stanu połączenia, wysyłka z timeoutem 0, błąd → log; usunąć zakomentowany marker `//#error`.
7. `radioMenuAudioBluetooth_ReturnInit`: dioda wg `isConnectionState()` (komentarz „ustawienie diody BT connection”).
8. Później ten sam wzorzec: Active antena (AM/FM/DAB), Media In (SD/USB) – gdy będą klasy tych urządzeń.
- Zmiana nazwy `errorLed` → `statusLed`: pominąć albo na samym końcu, osobny krok.
- Kolory (propozycja, potwierdzić przy kroku 6): CONNECTED – niebieski ciągły; CONNECTING / DISCONNECTING – miga niebieski/czarny; DISCONNECTED – zgaszona.

---

## !!! PRIORYTET 2 – ESP32: panic I2C slave TX przy starcie BT

- **Objaw (commit `e6e4edba`):** bez `vTaskDelay(pdMS_TO_TICKS(100))` w `app_main.cpp` przed `bt_audio_sink testBT(...)` → panic
  `assert failed: void i2cEngin_slave::i2cSlaveTransmit() i2c_engine_slave.cpp:639 (0)` (wspólna gałąź `errorInTransmition` / `timeoutInTransmition`).
  Z opóźnieniem 100 ms działa. Marker w `app_main.cpp` ~135 – zakomentowany przez użytkownika 2026-11-24 (`/* … */`), ESP32 się kompiluje.
- **Kontekst:** konstruktor `bt_audio_sink` (`bt_audio.cpp` ~270, `btAudioDeviceOff()`) + `btAudioDeviceOn()` wrzucają do kolejki TX ~11 ramek BT naraz,
  kilka ms po utworzeniu tasków I2C; `start()` A2DP równolegle inicjuje kontroler BT (NVS/flash/przerwania).
- **DIAGNOZA (2026-11-24, log UART ESP32) – wyścig przy starcie, hipoteza (a) potwierdzona, (b) i (c) odrzucone:**
  - log: `TIMEOUT_IN_TRANSMITION`, `DIAG TX FAIL: stateBefore:1 retVal:0x0 status_reg:0x03100000 fifo_st:0x00000380 int_raw:0x00000013 int_ena:0x00000880 | … slave_rw:0`;
    wcześniej `DIAG Reception to me` (STM32 pisał do ESP32, np. LED z menu);
  - `stateBefore:1` = `lenDataInTransmition`, `retVal:0` → `i2c_slave_transmit` + `i2cTxWaitForFifoLoaded` OK, impuls INT wysłany;
    `tx_fifo_cnt = 4` (bity 18-23 `status_reg`) → `len` leży w FIFO NIEodczytany; `slave_rw:0` → STM32 tylko pisał, nie czytał → po 500 ms timeout → `assert(0)` `:639`;
  - przyczyna: ESP32 odpowiada ACK na ping zaraz po konstruktorze `i2cEngin_slave`; STM32 po ACK czeka `ESP32_READY_SETTLE_MS` (150 ms, `hwConfigFile.h:20`),
    dopiero potem `esp32I2cInitialised = true` (`tasksFunctions.cpp` ~241) i tworzy `pESP32` (`initTaskFunctions()`); do tego czasu `HAL_GPIO_EXTI_Callback`
    celowo ignoruje INT. ESP32 w tym czasie tworzy taski i `bt_audio_sink` (~11 ramek) → pierwszy impuls INT trafia w „głuche okno” STM32 i przepada;
    impuls nie jest powtarzany → ESP32 czeka do timeoutu. `vTaskDelay(100)` przesuwa impuls za okno – zależność czasowa, nie poprawka;
  - problem ogólny: zgubienie JEDNEGO impulsu INT (start, restart ESP32 – pkt 5, zakłócenie) = zawsze panic.
- **Poprawka – propozycje (NIE zaakceptowane):** (1, rekomendacja) ramka „STM32 gotowy” wysyłana przez STM32 po `initTaskFunctions()`;
  `i2cSlaveTransmit` na ESP32 nic nie nadaje, dopóki jej nie dostanie – pomoże też przy restarcie ESP32;
  (2) ESP32 ponawia impuls INT (np. co 100 ms) do odczytu – wymaga zmiany zliczania impulsów na STM32 (dziś impuls = osobny odczyt);
  (3) dłuższe opóźnienia po którejś stronie – tylko obejście.
- **Dwie OSOBNE sprawy (ustalone 2026-11-24):**
  1. **Synchronizacja startu** (ramka „STM32 gotowy”, propozycja 1) – usuwa PRZYCZYNĘ tego panicu; to nie obsługa błędów, tylko uzgodnienie gotowości obu stron. Szybkie – robić najpierw.
     **Zachowanie ESP32 w czasie czekania (ustalone 2026-11-25)** – NIE trzymać ramek w kolejce TX do „gotowy”: kolejka TX ma 20 ramek (`i2c_engine_slave.cpp:344`), `i2cSendDataToTransisionQueue()` czeka max 10 ms (`:488`),
     a okno czekania może być długie (ping + `ESP32_READY_SETTLE_MS` + init STM32, w przyszłości ładowanie si4689 ~48 s) → przepełnienie. Dlatego do czasu „gotowy”:
     - **klawiatura** – ramki odrzucać od razu (stare wciśnięcia po starcie i tak nie powinny działać); dziś przy pełnej kolejce: log `Queue feeding error` + klawisz przepada (`tasksFunctions.cpp` ~253-256, długi POWER → `radioPowerOff()`), bez panicu;
     - **BT** – to informacja o STANIE (liczy się ostatni): nic nie wkładać do kolejki, po „gotowy” ESP32 wysyła jedną migawkę stanu (`sendToMaster*()`); dziś pełna kolejka przy ramce BT = panic (patrz pkt 2).
     Ramka „gotowy” NIE rozwiązuje wyścigu klawiatury na STM32 – ten jest już zabezpieczony osobno (patrz ZROBIONE).
  2. **Obsługa błędów zamiast `assert`** – potrzebna I TAK: impuls INT może zginąć w trakcie pracy (zakłócenie, restart ESP32, zajęta szyna), dziś każdy taki przypadek = panic.
     Docelowo: ESP32 po timeoucie – wyczyścić FIFO TX, zwolnić `pData` (albo ponowić N razy), wrócić do `idle`, zalogować; STM32 – przy braku odpowiedzi / śmieciach
     (zła suma, długość) odrzucić ramkę i ponownie się zsynchronizować, bez `assert`. Później, osobny większy temat (oba kontrolery) – patrz pkt 5 „Obsługa błędów”.
     **Także strona NADAWCY ramki (dopisane 2026-11-25):** ESP32 `bt_audio_sink::sendToMasterDeviceOnOffState()` / `...ConnectionState()` / `...AVRCPlayStatus()` / `...I2sPinsState()`
     mają `assert(frameQueued == pdTRUE)` (`bt_audio.cpp` ~49/58/67/76) → każde chwilowe zapchanie kolejki TX (20 ramek, np. STM32 zajęty dłuższą transmisją; start BT wrzuca ~11 ramek naraz) = panic.
     Docelowo: przy pełnej kolejce – log i pominięcie ramki stanu (`pData` zwalnia już `QueueSend`, brak wycieku); następna zmiana stanu albo migawka po „STM32 gotowy” przyniesie aktualny stan.
     To inna warstwa niż błędy transmisji na szynie (`i2c_engine_slave.cpp` / sterownik STM32) – przy realizacji objąć oba miejsca.
- **Na razie (decyzja użytkownika 2026-11-24):** obejście opóźnieniem `vTaskDelay` w `app_main.cpp` przed `bt_audio_sink`; poprawka później.
- Przy okazji: `testBT` nadal lokalny w `app_main` (nie `static`, patrz 4.2).
- Potem: pozostałe sprawy z kontekstu (decyzja użytkownika: najpierw LED, potem reszta).
- **2026-12-05:** obie sprawy (synchronizacja startu i obsługa błędów) weszły do planu w sekcji „OBSŁUGA BŁĘDÓW I2C” niżej (kroki 6, 7, 11).

---

## !!! OBSŁUGA BŁĘDÓW I2C STM32 ↔ ESP32 – analiza i plan (2026-12-05; kolejność względem PRIORYTETU 1 – do ustalenia, pytanie 5)

### Analiza (stan kodu na 2026-12-05, nic nie zmienione)
Dziś ESP32 → STM32 to 2 fazy (len 4 B po INT #1, dane po INT #2). Faza wynika WYŁĄCZNIE z liczenia impulsów INT po obu stronach – w danych nie ma nic, co ją identyfikuje → jeden zgubiony/nadmiarowy impuls rozjeżdża obie maszyny stanów na stałe.
- **A – rozsynchronizowanie faz:**
  - A1 zgubiony INT #1 (głuche okno STM32, zakłócenie, pełna kolejka adresów) → ESP32 timeout 500 ms → `assert` (`i2c_engine_slave.cpp:640`);
  - A2 zgubiony INT #2 → STM32 w `lenDataReceived` NA ZAWSZE (brak timeoutu między fazami; `ESP32_I2C_RX_TIMEOUT_MS` z komentarza `comunicationProtocol.h:44` NIE ISTNIEJE);
  - A3 sam timeout po jednej stronie nie wystarcza – rozjazd się utrwala (dane czytane jako len i odwrotnie → `assert` `comunication_esp32i2cComunicationDriver.cpp:228`);
  - A4 nadmiarowy INT (restart ESP32 – GPIO0 strapping, zakłócenie) → odczyt pustego FIFO → śmieciowa długość → `assert`;
  - A5 restart ESP32 w trakcie pracy – STM32 nie wie (ping tylko przy starcie);
  - A6 zaległe żetony w semaforze zliczającym nikt nie kasuje;
  - A7 STM32 nie porównuje len z fazy 1 z `header.dataSize`; CRC nie obejmuje fazy len.
- **B – timeouty:** `I2C_MASTER_STALL_ASSERT_MS` 10 s trzyma mutex szyny (si468x i reszta stoją); brak powiązania timeoutów STM32/ESP32; si4689 ~48 s ładowania.
- **C – walidacja ramek:** C1 ESP32 sprawdza tylko `dataSize <= 32` (brak `>= sizeof(nagłówek)`; `dataSize` 0/1 → CRC = 0, odczyt poza buforem); C2 nikt nie sprawdza `dataSize == sizeof(ramka grupy)`; C3 ESP32 bierze długość z nagłówka, nie z liczby odebranych bajtów (w `rx_data.data` stare bajty); C4 ramka STM32 → ESP32 dokładnie 32 B przekręca 5-bitowy `rx_fifo_end_addr` → uznana za obcą.
- **D – szyna STM32:** BUSY/START/STALL/NACK/BERR/ARLO/OVR/DMA → `assert` (`comunication_i2cEngine.cpp:285,293,407,452,460`, driver ESP32 `:181,:304`); `ping()` `:131`; nieznany adres w taskach (`tasksFunctions.cpp:53,73,102`); wynik `setI2cAdressToAdressQueue()` ignorowany (`tasksFunctions.cpp:139`) → zgubiony żeton.
- **E – ESP32:** TX timeout/błąd → `assert`, TX FIFO nieczyszczony; pełna kolejka w ISR → `assert` (`:185`); parser (`tasksFunctions.cpp:635,651,657`); nadawcy BT (`bt_audio.cpp` ~49/58/67/76); ESP32 jako master MCP23008 (`i2c_engine_master.cpp:83,104,132`).
- **F – zapis STM32 → ESP32 może przepaść bez śladu** (okno nieuzbrojonego odbioru, STM32 dostał ACK) – osobny, późniejszy temat (potwierdzenia / odświeżanie stanu).
- Zauważone przy okazji: `tasksFunctions.cpp:77-82` (STM32) sprawdza `pData == nullptr` dopiero PO wysłaniu.

### Ustalenia (decyzje użytkownika 2026-12-05)
1. **STM32: JEDNA metoda obsługi błędów `i2cMaster::i2cErrorHandler(addr7, i2cErrorType, halError)`: `switch` po adresie I2C, w `case` adresu drugi `switch` po rodzaju błędu** (pod przyszłe slave'y: si468x, TDA741x, 24C16 – nowy `case` adresu). Błędy szyny (NACK/BUSY/STALL/BERR…) w każdym `case` wołają wspólną metodę prywatną (np. `i2cBusRecovery()`) – bez powielania kodu (propozycja, do potwierdzenia przy kroku 2). Log UART + liczniki [adres][błąd] (liczniki pod własnym mutexem – handler wołany z kilku tasków). Błędy szyny zgłasza task trzymający mutex szyny; handler mutexu szyny NIE bierze.
2. **ESP32: JEDNA metoda `i2cErrorHandler()`** w tym samym stylu; zewnętrzny `switch` po roli: slave dla STM32 (I2C0) / master dla MCP23008 (I2C1). Błędy z ISR – tylko flaga/licznik, zgłasza task `i2cSlaveReceive`.
3. **Handler ZWRACA akcję (`i2cErrorAction`), wykonuje ją WYWOŁUJĄCY** (właściciel `pData` i stanu – zasada 13).
4. **Resynchronizacja – wariant 1: ESP32 → STM32 jedna faza, stała ramka 32 B** (dopełniona zerami, jeden impuls INT; STM32 zawsze czyta 32 B, długość z `header.dataSize`). Znika faza len i z nią A2/A3/A7; nadmiarowy INT = odczyt śmieci odrzucony walidacją. Ramka `RESYNC` (pomysł z 2026-11-08) przy wariancie 1 niepotrzebna. Po migracji na IDF 6.x i dłuższych ramkach – wrócić do tematu.
   Kierunek STM32 → ESP32 zostaje ze zmienną długością, **max 31 B** (C4) + `static_assert`.
5. **Logi błędów i ich obsługi – na UART** (STM32 `pPrintf`, ESP32 `printf`). Dioda – nie.
6. **Brak linii resetu ESP32** (użytkownik chce ją dodać w sprzęcie). Na razie akcja ostateczna: wyłączenie radia; w przyszłości w to miejsce reset ESP32 (miejsce oznaczyć komentarzem).
   **UWAGA:** STM32 NIE ma własnej linii power off (`main.h`: tylko UART, INT PB5, I2C1). Power off idzie ramką `MOTOR_SUBCOMMAND_POWER_OFF` do ESP32 → MCP23008 (`pMotor->radioPowerOff()`, ESP32 `tasksFunctions.cpp:201,:541`) → przy martwym ESP32 nie zadziała (pytanie 1).

### Ustalenia z 2026-11-08 (gałąź `poprawa-synchronizacji`, scalona 2026-11-15, usunięta 2026-12-05)
- Start: ping I2C (`isDeviceReady`) zamiast impulsu INT – ZROBIONE.
- **Wariant B (decyzja użytkownika):** w czasie resynchronizacji ramki do ESP32 do śmieci + `printf`.
- Niezaakceptowane wtedy: S6 (NACK / śmieciowa długość → `esp32I2cInitialised = false`, stan `idle`, `xQueueReset` semafora INT, ponowna pętla pingu w tasku `esp32IntReq`); `RESYNC` STM32 → ESP32 (zbędny przy wariancie 1); keep-alive z identyfikatorem uruchomienia ESP32; długi impuls INT = „ESP32 restart” (odłożone, wymaga EXTI na oba zbocza).

### Plan (każdy krok: diff → akceptacja)
1. Wspólne (`common/`): `typedef enum : uint8_t i2cErrorType` (szyna: NACK, BUSY, STALL, BERR, ARLO, OVR, DMA, START; protokół: zła długość, długość ≠ grupa, CRC, nieznana komenda, timeout, zły stan, brak pamięci, pełna kolejka, nieznany adres), `i2cErrorAction` (RETRY, DROP_FRAME, RESYNC_DEVICE, BUS_RECOVERED, DEVICE_OFFLINE, FATAL), komendy `I2C_COMMAND_GROUP_SYSTEM`: `ESP32_START`, `STM32_READY` (+ ewent. `KEEPALIVE`), stała ramki ESP32 → STM32 = 32 B.
2. STM32: szkielet `i2cErrorHandler()` BEZ zmiany zachowania (wszystko FATAL = log + `assert`), zamiana `assert(0)`/`//todo` (lista w D) na wywołania.
3. ESP32: to samo (`i2c_engine_slave`, parser, `i2c_engine_master`, flagi z ISR).
4. ~~Protokół ESP32 → STM32 jedna faza 32 B~~ – **ZROBIONE 2026-12-05 (kroki 4a–4c), test na sprzęcie: komunikacja działa – opis w ZROBIONE.** Zostaje na krok 2 (handler): sprawdzenie `header.dataSize == sizeof` ramki grupy i akcja DROP_FRAME zamiast `assert`.
5. ESP32: walidacja ramek STM32 → ESP32 – **zakres długości ZROBIONY (4c)**; zostaje: `== sizeof` grupy, liczba odebranych bajtów z `rx_fifo_end_addr` (C3).
6. ESP32 akcje TX: timeout → wyczyszczenie TX FIFO + ponowne załadowanie CAŁEJ ramki + impuls (N razy; sam ponowny impuls nie wystarczy – częściowy odczyt mógł zdjąć bajty), potem zwolnienie `pData`, `idle`, „łącze nieaktywne” (ramki aplikacji nie do kolejki do `STM32_READY`). Najpierw sprawdzić `fifo_conf.tx_fifo_rst` vs ring buffer sterownika IDF 5.2.
7. Synchronizacja startu/restartu (PRIORYTET 2, sprawa 1): `ESP32_START` po starcie ESP32; STM32 (po pingu startowym lub po `ESP32_START` w trakcie pracy) czyści żetony INT, wysyła `STM32_READY`, odświeża stan ESP32 (LED, BT On/Off). ESP32 przed `READY`: klawiatura odrzucana, BT – jedna migawka po `READY`. Przy tym kroku zapytać o usunięcie `vTaskDelay(100)` (`app_main.cpp:144`).
8. STM32 akcje szyny (wspólne): NACK → ponowienie N razy; BUSY/STALL → `I2C_Master_Abort()` + odzyskanie szyny (9 impulsów SCL + STOP na PB8/PB9 jako GPIO) + `HAL_I2C_DeInit/Init`; `I2C_MASTER_STALL_ASSERT_MS` 10 s → kilkadziesiąt ms.
9. STM32 eskalacja dla ESP32: błędy protokołu DROP → po N z rzędu RESYNC (krok 7) → po M nieudanych akcja ostateczna (pytanie 1); komentarz „tu przyszły reset ESP32”.
10. Keep-alive (jeśli zaakceptowany – pytanie 3) – wykrywa ESP32 zawieszony bez restartu („klawiatura nie odpowiada”).
11. Nadawcy: `bt_audio.cpp` – log i pominięcie ramki stanu zamiast `assert`; wynik `setI2cAdressToAdressQueue()` → handler.
- Później: F (potwierdzenia zapisów STM32 → ESP32), `case` si468x / TDA741x / 24C16.
- Liczby prób N, M – propozycje w diffach poszczególnych kroków.

### Pytania otwarte
1. Akcja ostateczna przy ESP32 całkiem martwym (power off przez ESP32 wtedy nie działa): a) log + ponawianie resync w nieskończoność (radio gra bez klawiatury), b) log + `assert`, c) power off tylko gdy ESP32 daje ACK a protokół się sypie, przy martwym ESP32 – a (rekomendacja: c).
2. Błędy programu (brak pamięci, za długa ramka, nieznany adres w kodzie) też przez handler z akcją FATAL (log + `assert`)? (rekomendacja: tak).
3. ~~Keep-alive: tak/nie~~ – **TAK** (2026-12-05), szczegóły niżej w „SYNCHRONIZACJA ŁĄCZA”.
4. ~~ESP32 wyłącza radio sam, gdy STM32 długo milczy?~~ – **NIE wyłącza** (2026-12-05): w stanie DOWN animacja koloru na 3. diodzie; docelowo własna obsługa przycisku POWER na ESP32 (niżej).
5. ~~Kolejność~~ – **najpierw synchronizacja / obsługa błędów I2C** (gałąź `poprawa-i2c`, 2026-12-05).

### SYNCHRONIZACJA ŁĄCZA STM32 ↔ ESP32 + keep-alive – ustalenia 2026-12-05 (schemat zaakceptowany)
**Powód:** po zmianie na jedną ramkę 32 B nie ma już faz do rozsynchronizowania; zostaje: czy druga strona żyje i czy się nie zrestartowała.
Dzisiejszy panic przy starcie z BT (PRIORYTET 2) = impuls INT ESP32 w „głuchym oknie” STM32 (`esp32I2cInitialised == false`) – log 2026-12-05: `stateBefore:1`, `tx_fifo_cnt 32`, STM32 w tym czasie pisał LED; bez BT brak panicu.
Wymagania użytkownika: start w dowolnej kolejności (ESP32 pierwszy / STM32 pierwszy); STM32 odporny na śmieci na I2C/INT przy programowaniu ESP32; ESP32 ma wiedzieć, że STM32 się przekręcił.
- **WERSJA OBOWIĄZUJĄCA – ustalenia użytkownika 2026-12-05 (zastępują wcześniejsze propozycje z tej sekcji):**
- **Komendy grupy `SYSTEM` jako `#define`** (jak inne grupy): `SYSTEM_I2C_SYNC 0x01`, `SYSTEM_I2C_SYNC_ACK 0x02`, `SYSTEM_I2C_KEEPALIVE 0x03`, `SYSTEM_I2C_KEEPALIVE_ACK 0x04`; zakomentowane `//#define SYSTEM_KEEPALIV …` użytkownika zostają.
  Ramka `i2cFrame_system`: nagłówek + podkomenda + `senderBootId` (boot ID nadawcy) + `echoBootId` (w `*_ACK`: boot ID z ramki, na którą odpowiada – stare ACK z poprzedniej sesji odrzucane); `static_assert` ≤ `I2C_FRAME_MAX_LEN`.
- **Boot ID** (losowe 16 bit przy każdym starcie): STM32 – **RNG sprzętowy** (włączony w CubeMX 2026-12-05: HSI48 48 MHz, Clock Error Detection = Enable, `hrng`, `MX_RNG_Init()`; projekt zostaje na FW_H7 V1.11.2 – „Continue”, bez migracji);
  przy błędzie `HAL_RNG_GenerateRandomNumber()` – boot ID z licznika taktów + log, bez `assert`. ESP32 – `esp_random()`.
- **Czasy:** `KEEPALIVE` **co 3 s** (nie zaśmiecać łącza); STM32 → DOWN po **5 kolejnych brakach** `KEEPALIVE_ACK` (~15 s); ESP32 → DOWN po 5 okresach (15 s) bez `KEEPALIVE`; `SYNC` w DOWN co 1 s. Wszystkie czasy jako `#define`.
- **Stan łącza = osobna struktura w obiekcie I2C** (wzór: `i2cRxMasterControl`): STM32 – `i2cLinkControl` w `esp32_i2cComunicationDriver`; ESP32 – w `i2cEngin_slave`.
  Pola: stan DOWN/UP, własny boot ID, boot ID drugiej strony, licznik braków, czas ostatniego keep-alive. Do tego **grupa zdarzeń FreeRTOS z bitem `I2C_LINK_UP`** (ustawia/kasuje nadzór łącza).
  STM32: task `i2cLink` (niski priorytet) tylko wywołuje metody obiektu (`SYNC`, `KEEPALIVE` przez istniejącą kolejkę TX, liczenie braków, akcja przy DOWN). ESP32: timer/mały task co okres – wiek `KEEPALIVE`, karuzela w DOWN; `SYNC_ACK`/`KEEPALIVE_ACK` wysyła parser ESP32 przez istniejącą kolejkę TX.
- **Wstrzymanie tasków do czasu UP – w samych taskach, przed `while`:** `xEventGroupWaitBits(..., I2C_LINK_UP, ..., portMAX_DELAY)` (task śpi, bez odpytywania; kolejność tworzenia tasków bez zmian).
  ESP32: start BT (`bt_audio_sink` + `btAudioDeviceOn()` w `app_main`) czeka na bit → **przy starcie nie leci żadna ramka BT** (usuwa przyczynę panicu PRIORYTETU 2). STM32: task menu (`manageRadioButtonsAndMenu`) czeka na bit.
  NIE czekają: klawiatura ESP32 (POWER w DOWN) i same taski I2C (`SYNC`/`KEEPALIVE`).
- **Bramka w JEDNYM miejscu wysyłki/odbioru po każdej stronie** (zamiast sprawdzania w każdym `while`): w DOWN tylko ramki `SYSTEM`. ESP32 `i2cSendDataToTransisionQueue()` – inne odrzucane (`delete[] pData`, `pdFALSE`); STM32 task wysyłki – inne odrzucane (`pData` zwalnia task jak dziś), odbiór przyjmuje tylko `SYSTEM`.
  Konstruktory wysyłające LED przy starcie (`radioMenu`) bez zmian – ich ramki odpadną na bramce.
- **Po (ponownym) UP** z nowym boot ID ESP32 (restart/reset/programowanie ESP32): STM32 **koniecznie wykonuje init i post-init aktywnego urządzenia** (`deviceInit()` itd.), żeby diody, silnik i reszta się zgadzały. Nowy boot ID STM32 → ESP32 wysyła migawkę stanu BT.
- **Zerwanie łącza w trakcie transmisji = obsługa błędów, minimalna wersja już w krokach synchronizacji:** błąd transportu (STM32: NACK, szyna zajęta, timeout DMA; ESP32: timeout wysyłki) → log, odrzucenie ramki (`pData` wg mapy niżej), zgłoszenie do nadzoru łącza; kolejne błędy → DOWN → `SYNC` → re-init.
  ESP32 dodatkowo: reset TX FIFO + powrót do `idle` (bez tego wysyłka staje na zawsze). Pełna obsługa błędów (wspólny handler, odzyskiwanie szyny, reszta assertów z mapy) – PO synchronizacji.
- **Akcja STM32 przy DOWN (po 5 brakach):** wywołanie tej samej funkcji co `POWER_ON_OFF_LONG_RELEASED` + ustawienie GPIO wyłączającego (GPIO – użytkownik poda później); w tym miejscu `//todo: reset ESP32 linią GPIO (HW do dorobienia) – N prób; jeśli nie pomoże – power off`.
- **ESP32 w DOWN:** karuzela kolorów na 3. diodzie (`errorLed`, R → G → B → biały …; „fałszywe” ramki `i2cFrame_hmiLeds` do kolejki LED); **`POWER_ON_OFF_LONG_RELEASED` (`0xfe`) → ESP32 sam robi power off** (GPIO power off – użytkownik poda później, na razie `pMotor->radioPowerOff()` przez MCP23008).
- **Kroki (każdy z testem na sprzęcie):**
  - **S1 – ZROBIONE i PRZETESTOWANE 2026-12-05** (opis w ZROBIONE) – `#define SYSTEM_I2C_*`, ramka `i2cFrame_system` + `static_assert`, struktury łącza (boot ID: RNG / `esp_random`); STM32 wysyła jeden `SYNC` po starcie, ESP32 odpowiada `SYNC_ACK`; obie strony TYLKO logują. Test: logi z boot ID w obu kolejnościach startu.
  - **S2** – ESP32: stan DOWN/UP, grupa zdarzeń, bramka w `i2cSendDataToTransisionQueue`, BT czeka na `I2C_LINK_UP`, po UP migawka BT; timeout wysyłki → reset FIFO, `idle`, zgłoszenie do nadzoru (zamiast `assert` `i2c_engine_slave.cpp:604`). Test: brak panicu startu z BT; zatrzymanie STM32 w debuggerze nie wywraca ESP32.
  - **S3** – STM32: task `i2cLink` (`SYNC` co 1 s w DOWN), grupa zdarzeń, bramka w wysyłce/odbiorze, menu czeka na `I2C_LINK_UP`; NACK / błędy odczytu → log, odrzucenie, zgłoszenie do nadzoru; nowy boot ID ESP32 → init + post-init aktywnego urządzenia. Test: programowanie/reset ESP32 przy działającym STM32 – STM32 bez assertu, wszystko wraca samo.
  - **S4** – keep-alive co 3 s, DOWN po 5 brakach; STM32: power off (long release + GPIO, `//todo` reset); ESP32: karuzela + POWER long release → power off; nowy boot ID STM32 → migawka BT. Test: reset i zatrzymanie każdej ze stron w trakcie pracy.
  - **S5** – usunięcie obejść czasowych (`vTaskDelay(100)` w `app_main.cpp`, ewent. `esp32I2cInitialised` / `ESP32_READY_SETTLE_MS`) – za zgodą użytkownika.
  - Potem: pełna obsługa błędów (kroki 1–3, 8, 9, 11 dawnego planu).
- **USUWANIE `assert` – mapa `pData` i stanu (przegląd 2026-12-05; zasada 13).** Po usunięciu `assert` kod ZA nim zaczyna się wykonywać – przy każdym usuwanym `assert` sprawdzić: kto zwalnia `pData`, czy nie ma podwójnego zwolnienia, czy stan wraca do `idle`.
  - **WYCIEK po usunięciu `assert`:** ESP32 parser `i2cReceivedDataParser` (`tasksFunctions.cpp` ~634), `case I2C_COMMAND_GROUP_NVS: assert(0);` – `pData` NIE jest zwalniane (inaczej niż `default` i błąd CRC). Przy usuwaniu dodać `QueueDeleteDataFromPointer(parsingData)`.
  - **ZAWIESZENIE stanu po usunięciu `assert`:**
    - ESP32 `i2cSlaveTransmit` `timeoutInTransmition` / `errorInTransmition` (`i2c_engine_slave.cpp` ~585-611): `pData` już zwalniane, ale stan NIGDY nie wraca do `idle` → wysyłka stoi na zawsze; w S3: reset TX FIFO + `idle`.
    - ESP32 callback ISR `i2c_slave_rx_done_callback` (`assert(queueSendResult == pdTRUE)` ~183): pełna kolejka zdarzeń = zgubione zdarzenie i nieuzbrojony odbiór (bez `pData`).
    - STM32 `esp32I2cIntrrruptRequest` (`tasksFunctions.cpp` ~140, `default`): stan `errorpackageDataInReception` nigdy nie wraca do `idle` → STM32 przestaje czytać ESP32; przy usuwaniu – reset stanu (S4).
  - **Bezpieczne (`pData` zwalniane także bez `assert`):** ESP32 `i2cSendDataToTransisionQueue`, `i2cSlaveReceive`, błąd CRC i `default` w parserze, `bt_audio.cpp` `sendToMaster*()` (`QueueSend` zwalnia przy pełnej kolejce), kolejki LED/silnika (`QueueSend`); STM32 `masterReceiveData`, `masterTransmitData` (zwalnia task TX), `parseReceivedData` `default` (zwalnia task parsera), budowanie ramek LED/silnika (`nothrow` + `return pdFALSE`), nieznany adres w taskach TX/RX.
  - Znane osobno: STM32 `tasksFunctions.cpp:77-82` sprawdza `pData == nullptr` dopiero PO wysłaniu.

---

## 0. Zasady pracy z użytkownikiem (OBOWIĄZKOWE)

1. **Nigdy nie zmieniaj kodu z własnej inicjatywy.** Kolejność: ustalenia (tylko otwarte kwestie) → plan → **diff w czacie (ścieżka + numery linii)** → wyraźna akceptacja → dopiero wtedy edycja.
2. **Krok po kroku:** jedna logiczna zmiana = jeden krok = osobna akceptacja.
3. **Akceptacja musi być jednoznaczna** („akceptuję”, „tak, wprowadź krok X”). „Poprawmy to”, „dodaj X”, „robimy i tak” = dopisanie do planu, **NIE akceptacja diffa** – dopytaj.
4. **Nie usuwaj kodu bez pytania** (także „duplikatów”). Zakomentowany kod użytkownika zostaje.
5. Problemy zauważone przy okazji – **zgłaszaj, nie poprawiaj**.
6. Reużywaj istniejący kod; styl jak w otoczeniu (taby, komentarze po polsku).
7. Asercje: **operacja zawsze poza makrem, w `assert`/`configASSERT` tylko sprawdzenie wyniku** (wzorzec w obu projektach, patrz ZROBIONE – asercje).
8. Spójność STM32 ↔ ESP32: enumy w ramkach I2C jako `typedef enum : uint8_t` we wspólnym pliku.
9. Podczas debugowania na żywo pytaj zwykłym tekstem (nie narzędziem wielokrotnego wyboru).
10. Commit / push – **tylko na prośbę użytkownika**. Przed commitem **zaktualizuj ten plik kontekstu** (wchodzi w ten sam commit); rzeczy zrobione przenoś do sekcji ZROBIONE na końcu.
11. **„Zaczynamy krok X” = pokaż diff kroku X w czacie i czekaj** – NIE zapisuj od razu. Odpowiedzi na pytania projektowe też nie są zgodą na pisanie kodu.
12. **Wzorce z TEGO SAMEGO kontrolera:** na STM32 rób jak w kodzie STM32, na ESP32 jak w ESP32 (nie przenoś mechanizmów między nimi).
13. **Pamięć dynamiczna:** w każdym kroku wskaż, kto jest właścicielem `pData` i gdzie jest zwalniane – po użyciu ORAZ na każdej ścieżce błędu (przed `assert`); pilnuj też podwójnego zwolnienia.
14. **Nazwy blokad (2026-11-25):** uchwyt/funkcja/metoda obsługująca mutex ma „Mutex” w nazwie, nie „Semaphore” (także w komentarzach i zakomentowanym kodzie).
15. **`new` (2026-11-25):** zawsze `new (std::nothrow)` + `assert`/`configASSERT` (albo `if` + obsługa) zaraz po nim – w obu projektach wyjątki C++ są wyłączone.

---

## 1. Środowisko

| | |
|---|---|
| ESP32 | `02_Firmware/01_ESP32/HMI_and_bluetooth` – ESP-IDF `release-v5.2` (`C:/esp/release-v5.2/esp-idf`), Espressif-IDE, biblioteka **ESP32-A2DP** (pschatzmann) + arduino-audio-tools |
| STM32 | `02_Firmware/02_STM32/Radio_main` – STM32H7A3RITx, STM32CubeIDE 1.15.1, HAL, FreeRTOS 10.3.1 |
| Pliki wspólne | `HMI_and_bluetooth/main/common/` (`comunicationProtocol.h`, `comunicationStructures.h`, `i2c_slave_master_queueClass`, checksum) – kompilowane w obu projektach |
| Debug ESP32 | J-Link CE + OpenOCD. Działa konfiguracja z **ręcznie wpisanym gdb 12.1**; `${GDB_CLIENT_EXECUTABLE}` (gdb 16.3) wywala „Process not Terminated” (timeout 10 s wtyczki Espressif) |
| F3 w Espressif-IDE | wymaga `HMI_and_bluetooth/build/compile_commands.json` (znika po Clean → Build) i edytora „C/C++ Editor (LSP)” |
| Sprawdzanie kompilacji bez IDE | ESP32: `clangd --check=<plik>` z `--compile-commands-dir=build`; STM32: `make <obj>` w `Radio_main/Debug` z `make` i `arm-none-eabi` z pluginów STM32CubeIDE 1.15.1 |
| Pełny build z terminala (działa 2026-11-23) | STM32: `make -j8 all` w `Radio_main/Debug` (toolchain + make z pluginów `C:\ST\STM32CubeIDE_2.0.0`; nowy plik .cpp trafia do makefile dopiero po odświeżeniu/buildzie w CubeIDE). ESP32: ESP-IDF `C:\esp\v5.2.8\esp-idf` (EIM, `IDF_TOOLS_PATH=C:\Espressif`), `idf.py -B <katalog w scratchpad> build` – nie rusza `build/` IDE. clangd bez ścieżek include projektu zgłasza fałszywe błędy – miarodajny jest tylko build |

---

## 4. DO ZROBIENIA – Bluetooth

### 4.1 TEST NA SPRZĘCIE (NAJPIERW – wgrać OBA firmware'y; wszystko z sekcji ZROBIONE jest tylko skompilowane)
- **Start radia:** printf, ping ESP32 (`isDeviceReady` – teraz pod mutexem szyny), LED, stepper, klawiatura/enkodery, menu (obiekty statyczne, listy menu z `addAtEnd()` – `nothrow`), NVS na ESP32.
- **Klawisz/enkoder w trakcie startu STM32:** log `keyboard frame dropped - radioMenu not created yet`, bez crasha.
- **Mutexy:** EQ → powrót po ~12 s do tego samego urządzenia; długie EQ (powrót od razu); krótkie VOL w EQ (następne urządzenie); kilka cykli wejścia/wyjścia z EQ;
  ESP32: podświetlenie przy starcie, mignięcie przy klawiszu, diody stałe/migające po ramkach LED ze STM32.
- **BT odbiór na STM32:** log UART `BT audio device log: ...` przy starcie ESP32 (On), połączeniu telefonu, play/pause, rozłączeniu; podgląd `radioStruct.audioDevices.bluetooth` / `*pBtAudio` w Live Expressions.
- **BT na ESP32:** On → telefon łączy się → Off: telefon traci radio z listy wyszukiwania, STM32 dostaje DISCONNECTED/STOPPED/piny/OFF;
  On ponownie: telefon łączy się sam (auto-reconnect po Off→On); podwójne On / Off, rozłączenie z telefonu, wyłączenie telefonu; log ramek I2C po stronie ESP32 i kolejność high-Z → OFF.
- ~~**I2C jedna ramka 32 B**~~ – **ZALICZONE 2026-12-05** (komunikacja działa, GOLDEN SAMPLE na `main`); linie testowe `TEST kroku 4` usunięte.
  Przy kolejnych testach nadal sprawdzać: brak `TIMEOUT_IN_TRANSMITION` i `RX/TX frame length out of range` w logach.

### 4.2 ESP32 – task / obsługa komend od STM32 (połączenie, granie)
- **Brakuje całej ścieżki odbioru ramek BT na ESP32** (parser → kolejka → task BT):
  - parser `i2cReceivedDataParser` (`tasksFunctions.cpp` ~633) ma `case` dla KEYBOARD/NVS/LEDS/STEPPER – **brak `I2C_COMMAND_GROUP_BTAUDIO`**;
  - klasa `bt_audio_sink` **nie ma kolejki** na ramki od parsera ani taska, który by je obsługiwał.
  - Wzorzec do powielenia (już działa): LED – `Leds_backlight.{h,cpp}`: `i2cQueue4DynamicData* ParserDataToLedsDataQueue` + `QueueSendDataToLedTask()` / `QueueReceive()` / `QueueDeleteDataFromPointer()`, w parserze `case I2C_COMMAND_GROUP_LEDS` → `pLedDisplay->QueueSendDataToLedTask(&parsingData)` + `vTaskResume(handlerTask_ledDisplay)`; analogicznie silnik – `StepperOptoPowerOFF` (`ParserDataToStepperMotorDataQueue`) + task `stepperMotorDataParser`.
- Dodać obsługę:
  - On / Off BT (`btAudioDeviceOn/Off`),
  - komendy odtwarzania (`audioSinkCommand`: Play/Stop/Pause/Next/Previous/FF/Rew → metody `btAudio*`, dziś `protected`),
  - **żądania stanu** (STM32 pyta → `sendToMaster*()`); do zaprojektowania subcommand(y) „request”.
- Obiekt `testBT` jest **lokalny w `app_main`** (żyje, bo `app_main` kończy się pętlą `vTaskDelay`) – parser nie ma do niego dostępu → globalny wskaźnik jak `pMotor`/`pLedDisplay` w `tasksFunctions.cpp`, obiekt **`static`** (dziś leży na stosie taska `main`, a `bt_audio_sink` ma dużą strukturę stanu); wzorzec: `static bt_audio_sink btAudioObject(...); pBtAudio = &btAudioObject;`.
- `app_main.cpp`: `testBT.btAudioDeviceOn()` przy starcie – docelowo On/Off decyduje STM32 (menu).
- Obsługa błędów połączenia z telefonem (nieudany reconnect, ESP_AVRC_PLAYBACK_ERROR, rozłączenie w trakcie grania) – ustalić, co raportować do STM32.
- Opcjonalnie: wysyłanie pozostałych pól (`audioState`, metadane, głośność, pozycja) – nowe subcommandy, tylko jeśli STM32 ich potrzebuje.

### 4.3 STM32 – obsługa komunikatów BT (odbiór ZROBIONY – patrz ZROBIONE)
- Po teście: wysyłka STM32 → ESP32 (On/Off, Play/Next…, żądania stanu `get...()`) – w tej samej klasie `btAudioDevice`, jak `ledsController` / `StepperOptoPowerOFF` przez `pi2cMaster->getTransmitQueue()`.
  `get...()` = TYLKO wysłanie żądania do ESP32 (zwraca, czy ramka trafiła do kolejki TX), odpowiedź asynchronicznie przez parser → struktura → `is...()`; **jak potwierdzić, że odpowiedź przyszła – do ustalenia** (I2C asynchroniczne, dziś brak takiej flagi).
- **Reakcja na rozłączenie telefonu** (np. telefon się wyłączy) – po to ESP32 wysyła stan połączenia.
- **Odpytywanie:** gdy brak połączenia, STM32 co jakiś czas pyta ESP32 o stan BT (mechanizm z 4.2).
- STM32 wie z ramek, że BT nie jest połączony i trzeba go połączyć.
- Przełączanie źródła audio dopiero po `highZenabled` / OFF od ESP32 (wspólna szyna I2S do DAC).

### 4.4 STM32 – menu Bluetooth: Init / ReturnInit / DestroyInit + bindowanie klawiszy
- Węzeł „Bluetooth” w `menu_radioMenu.cpp:75-76` → `radioMenuAudioBluetooth_Init / _ReturnInit / _DestroyInit` w `menu_radioMenu_audio_bluetooth.cpp` (szkielet; „bindowanie klawiatury” w ReturnInit ~37).
- Init → wysłać On BT do ESP32; DestroyInit → Off (i czekać na high-Z/OFF przed następnym źródłem); ReturnInit → stan zachowany/odświeżony.
- Bindowanie klawiszy: Play/Pause, Next, Previous, FF/Rew → komendy do ESP32.
- **Zabezpieczenia komend odtwarzania po OBU stronach** (STM32: nie wysyłać przy BT niepołączonym; ESP32: guardy już są, rozszerzyć o stan połączenia, jeśli trzeba).
- Obsługa błędów połączenia BT z telefonem i innych (pokazać w menu / LED?).

### 4.5 Na koniec: usunięcie BTstack – **ZAPYTAJ UŻYTKOWNIKA**
- `app_main.cpp` ~149: `#if USED_BLUETOOTH_STACK == USE_BTSTACK btstack_init(); btstack_main(); btstack_run_loop_execute(); #endif` (+ `//TODO: ten stosu susunąć`), include `a2dpSikn/a2dp_sink_demo_main_incl_err.h` (~29-31), `hwConfigFile.h:16-18` (`USE_BTSTACK`), komponent `Components/btstack/`, `main/a2dpSikn/`, wpisy w `main/CMakeLists.txt`.
- **Przed zmianą zapytaj:** usunąć całkiem, zakomentować, czy zostawić za `#if` (dziś wyłączone przez `USED_BLUETOOTH_STACK = USE_ESP32A2DP`).

### 4.6 Drobne (zgłoszone, czekają na decyzję)
- ESP32 `i2c_engine_slave.cpp`: destruktor `i2cEngin_slave` NIE usuwa kolejek `i2cSlaveReceiveDataToDataParserQueue` / `i2cSlaveTransmitDataQueue` (`:506` tylko zakomentowany stary kod) – dziś bez skutku (obiekt `static`, nigdy niszczony).
- ESP32 `NVSeeprom.cpp:570`: komentarz „para do new char[] z konstruktora (NVSeeprom.cpp:29)” – numer linii nieaktualny (teraz :30).
- `bt_audio.cpp`: brak wcięcia w `btAudioNext()`; literówki w nazwach typu `Transision`, `Intrrrupt` – tylko jeśli użytkownik zechce.
- Pliki `bt_audio — kopia.cpp/.h` w `main/bt_audio/` – do decyzji użytkownika (w `.cpp:37` została stara nazwa `BT_SUBCOMMAND_onConnCallback` – plik niekompilowany, nie ruszany).
- **STM32 – `malloc`/`free` newlib prawdopodobnie NIE są thread-safe:** `configUSE_NEWLIB_REENTRANT 1`, ale brak `newlib_lock_glue.c` / własnych `__malloc_lock`/`__malloc_unlock`; `new`/`delete` `pData` działa równolegle w kilku taskach (odbiór I2C, parser, TX, printf) → ryzyko rzadkiego uszkodzenia sterty. Do sprawdzenia (osobny temat). `new` idzie na stertę newlib (`_sbrk`), NIE na stertę FreeRTOS (`heap_4`, 30 KB).
- **STM32 – parser może stać do 700 ms:** `keyboardToRadioMeny()` ignoruje wynik `queueRadioMenuKbrdSend()`, które czeka do 700 ms (`menu_radioMenu.cpp:178-179`) – przy zapchanym menu task parsera blokuje też ramki BT i resztę odbioru z ESP32.
- `device_StepperOptoPowerOFF.cpp:59-74` (STM32): luźne deklaracje funkcji spoza klasy i powtórzone `#define MOTOR_SUBCOMMAND_*`.
- **SPRZĘT (następna wersja płytki):** BUT_1 = GPIO36, BUT_2 = GPIO39 – errata ESP32: szpilki ~80 ns w dół przy pracy radia BT (fałszywe przerwania). Programowo odfiltrowane (ZROBIONE, 2026-12-05); docelowo przenieść przyciski na inne GPIO albo dodać filtr RC (np. 10 kΩ / 10 nF).

---

## 5. DO ZROBIENIA – I2C / ogólne (przeniesione z poprzedniego kontekstu)

- **Restart ESP32 w trakcie pracy STM32:** ping jest tylko przy starcie STM32; reset ESP32 później (panic, flashowanie, EN) → zbocza z bootu liczone jako tokeny → śmieci → assert. (dawne 7.5.8) → plan: sekcja „OBSŁUGA BŁĘDÓW I2C”, kroki 4 i 7.
- `ESP_I2C_BUS_DELAY` 7 ms – próba zmniejszenia osobnym krokiem, z testem szybkich serii ramek LED.
- Obsługa błędów zamiast `assert` (`//todo: zrobić obsługę błędów komunikacji i2c dla stm32 i esp32`). Konkretny przypadek i zakres – PRIORYTET 2 („Dwie OSOBNE sprawy”, pkt 2); całość – sekcja „OBSŁUGA BŁĘDÓW I2C” (2026-12-05).
- Opcja (niezaakceptowana): mutex szyny I2C → mutex rekurencyjny.
- si4689: obrazy ~520 kB, I2C1 ~100 kHz → ~48 s ładowania; `HOST_LOAD` porcjami, oddawać mutex szyny po porcji; rozważyć 400 kHz lub SPI flash.
- ESP32 (znane, niepoprawione): okno między callbackiem a ponownym `i2c_slave_receive()` dla RX; okno INT#1 → odczyt len niechronione.
- STM32 (znane, niepoprawione): `i2cMasterTransmitToSlaveDataTask` ma `vTaskDelay(3000)` w każdej iteracji.
- Migracja ESP32 na ESP-IDF 6.x – **na sam koniec** (usuwa błąd sterownika I2C slave 5.2 i obejścia: ramka max 32 B).
- Decyzje użytkownika: printfy DIAG ESP32 zostają; IWDG – nic nie robimy; `adapter speed` 12000 (przy problemach z flashowaniem 2000).
- **Ostatni krok projektu:** usunąć ten plik z repozytorium.

---
---

## ZROBIONE (wszystko tylko skompilowane – NIEtestowane na sprzęcie, test w 4.1)

### Łącze STM32 ↔ ESP32 – krok S1: `SYNC` / `SYNC_ACK` z boot ID (2026-12-05, gałąź `poprawa-i2c`, PRZETESTOWANE na sprzęcie)
- **Wspólne:** `systemStruct` (podkomenda + unia `systemUnion`, pole `linkData`: `senderBootId`, `echoBootId`) w `comunicationStructures.h`; ramka `i2cFrame_system` (10 B) + `static_assert` i `#define SYSTEM_I2C_SYNC 0x01 / _SYNC_ACK 0x02 / _KEEPALIVE 0x03 / _KEEPALIVE_ACK 0x04` z opisem protokołu w `comunicationProtocol.h`. Zakomentowane `//#define SYSTEM_KEEPALIV …` użytkownika zostały.
- **STM32:** RNG włączony w CubeMX (HSI48, Clock Error Detection = Enable, `rng.c/h`, FW_H7 V1.11.2 – „Continue”, bez migracji); `i2cLinkControl` w `esp32_i2cComunicationDriver` (`ownBootId`, `peerBootId`); `linkGenerateBootId()` (RNG, przy błędzie SysTick + log), `linkSupervise()`, `linkSendSync()`, `SystemFrameParser()` (switch po podkomendzie), `linkHandleSyncAck()` (przyjmuje tylko `echoBootId == ownBootId`); task `i2cLink` (`i2cLinkSupervisor`, prio +1, co `I2C_LINK_SYNC_PERIOD_MS` = 1 s, `hwConfigFile.h`) – S1: `SYNC` do pierwszego `SYNC_ACK`.
- **ESP32:** `i2cLinkControl` w `i2cEngin_slave` (boot ID z `esp_random()`), `linkHandleSync()` (log, wykrycie restartu STM32, odpowiedź `SYNC_ACK`), `linkSendSystemFrame()` (wspólna dla `SYNC_ACK` i w S4 `KEEPALIVE_ACK`); `SystemFrameParser()` w `tasksFunctions.cpp` (switch po podkomendzie); parser zwalnia `pData` ramki SYSTEM w `case I2C_COMMAND_GROUP_SYSTEM` (w innych gałęziach właściciel jest inny – LED/silnik przekazują `pData` dalej).
- **Test na sprzęcie (Claude, ST-Link + J-Link + COM5/COM10, BT wyłączony):** A – start obu: jeden `SYNC`, `SYNC_ACK` z `echo == own` po ~50 ms, potem cisza ✅; C – reset STM32: ESP32 `STM32 restarted (bootId changed)` ✅; B – ESP32 puszczony z resetu po 6 s: STM32 czeka w pętli pingu, `SYNC`/`SYNC_ACK` 0,5 s po starcie ESP32, bez assertu ✅; D – reset ESP32 (RTS): bez panicu, STM32 nie wie o restarcie (zgodnie z planem – S3).
  Znane (S3): restart ESP32 z zakłóceniami na INT (panic / programowanie) → STM32 `assert` NACK w `masterReceiveFromESP32_DMA` + `esp32I2cIntrrruptRequest` stan 3 (zgłoszone przez użytkownika).
- **Procedura testów sprzętowych (Claude):** COM10 = ESP32 (CP210x, 115200), COM5 = STM32 (ST-Link VCP, 115200); STM32 – `STM32_Programmer_CLI` (`-halt`, `-w elf -v`, `-rst`); ESP32 – wgrywanie przez **J-Link + OpenOCD** (`program_esp_bins . flasher_args.json verify reset exit`, `adapter speed 2000`), esptool przez COM10 NIE działa (brak auto-download); reset ESP32 linią RTS na COM10. **Przed wgraniem ESP32 – halt STM32** (programowanie sieje na I2C/INT). IDE (sesje debug, monitory, PuTTY) muszą zwolnić sondy i porty.


### ESP32 – fałszywe przerwania przycisków GPIO36/39 przy włączonym BT (2026-12-05, PRZETESTOWANE na sprzęcie)
- Objaw: na STM32 ciągle `b 0 - there is no button in array` przy włączonym BT (bez BT – brak). Przyczyna: errata ESP32 – GPIO36/39 (BUT_1/BUT_2) dostają szpilki ~80 ns w dół przy pracy radia → przerwanie NEGEDGE → `button_isr_handler` zeruje `latchedState`, wyłącza przerwania WSZYSTKICH wejść klawiatury (enkodery też – ryzyko gubienia kroków) i startuje debounce → brak wciśnięcia → ramka `{'b', 0}` do STM32.
- Naprawa (`keyboard.cpp`, `button_isr_handler`): na wejściu `buttonsGetLevel() == BUTTONS_ALL_RELEASED` (`keyboard.h`, `0b01111111`) → szpilka, wyjście bez timera. Ta sama stała w warunku końca debounce. Test: brak `b 0`, przyciski, kombinacje i enkodery działają.
- Zadanie sprzętowe – 4.6.

### I2C – jedna ramka ESP32 → STM32 o stałej długości 32 B (2026-12-05, gałąź `poprawa-i2c`, kroki 4a–4c, PRZETESTOWANE na sprzęcie)
- **Nagłówek** `i2cFrame_commonHeader`: `dataSize` z `size_t` na `uint8_t` → 3 B bez wypełnienia (było 8 B). `dataSize` = długość CAŁEJ ramki. Ramki: klawiatura 5 B, BT 5 B, silnik 12 B, LED 21 B.
- **Stałe** (`comunicationProtocol.h`, wyliczane z `ESP32_SLAVE_RECEIVE_BUFFER_LEN` = FIFO 32):
  - `I2C_FRAME_LEN_ESP32_TO_STM32` = 32 – odczyt zawsze całego FIFO; odczyt wykrywany po `tx_fifo_cnt == 0` (rejestr 6-bit, mieści 32);
  - `I2C_FRAME_MAX_LEN` = 31 – limit każdej struktury ramki; zapis 32 B przekręca 5-bitowy `rx_fifo_end_addr` i ESP32 gubi ramkę (C4).
- **Kontrola długości:** przy kompilacji `static_assert` pod każdą strukturą `i2cFrame_*` (obowiązkowy dla nowych). W kodzie zakres `[sizeof(nagłówek) .. I2C_FRAME_MAX_LEN]` w 4 miejscach: ESP32 `i2cSendDataToTransisionQueue` / `i2cSlaveReceive`, STM32 `masterTransmitData` / `masterReceiveData`.
- **ESP32** `i2cSlaveTransmit`: `txFrame[32]` (ramka + zera), jeden `i2c_slave_transmit`, jeden impuls INT; usunięte stany `lenDataInTransmition`/`lenDataTransmited`. Ring buffer 64 B = 2 × 32 → ramka nigdy nie dzielona na końcu bufora (sprawdzone w `i2c_slave.c` IDF 5.2).
- **STM32** `masterReceiveData`: jeden odczyt 32 B, długość z nagłówka; usunięte `lenDataInReception`/`lenDataReceived`/`dataSizeToRead`/`static_assert(size_t)`.
- **pData:** przy błędzie odczytu / złej długości bufor zwalniany na miejscu (STM32 `masterReceiveData`, ESP32 `i2cSendDataToTransisionQueue`); ESP32 nie alokuje dla ramki o złej długości. Bez zmian: sukces – zwalnia parser / kolejka przy przepełnieniu.
- Błędy nadal `printf` + `assert` – zamiana na handler w krokach 2–3.

### `new` zawsze z `(std::nothrow)` + sprawdzenie wyniku (2026-11-25, STM32 + ESP32)
Powód: STM32 `-fno-exceptions`, ESP32 `CONFIG_COMPILER_CXX_EXCEPTIONS` wyłączone → zwykłe `new` przy braku pamięci robi `abort()` bez informacji, a `assert`/`configASSERT` za nim są martwe; z `nothrow` jest `nullptr` → assert z plikiem i linią.
- **STM32 `menu_myList.cpp`:** `addAtEnd()` – `new (std::nothrow) myList` (jak `addAtBeginning()`); konstruktor `myList` – puste `assert(this)` usunięte, zamiast niego `assert(pointerListHeader)` na początku (przed pierwszym użyciem nagłówka).
- **ESP32:** `i2c_engine_slave.cpp` – 2 kolejki (`configASSERT` teraz działa) + bufor `data_rd` (`nothrow` + `assert`); `Leds_backlight.cpp`, `StepperOptoPowerOFF.cpp` – kolejki parsera (`#include <new>` + `nothrow`); `bt_audio.cpp` – `i2s`, `a2dp_sink` (`nothrow` + `assert`); `NVSeeprom.cpp` – `namespaceName` (`#include <new>` + `nothrow` + `assert` przed `strcpy`).
- Przegląd końcowy: w kompilowanym kodzie obu projektów NIE ma już `new` bez `nothrow` (poza komentarzami i niekompilowanym `bt_audio — kopia.cpp`; biblioteki w `components/` nie przeglądane). Zwalnianie sprawdzone: `deleteList()` list menu (`delete` każdego węzła, wołane w destruktorze `radioMenu` dla 3 list), kolejki w destruktorach, `delete[]` `namespaceName`, `pData` przez `QueueDeleteDataFromPointer()`.
- Zasada na przyszłość: każde `new` → `new (std::nothrow)` + `assert`/`configASSERT` (albo `if` + obsługa) zaraz po nim.

### Mutexy zamiast semaforów binarnych (2026-11-25, STM32 + ESP32)
Zasada: blokada zasobu (Take i Give w tym samym tasku, nigdy z ISR) = **mutex** (`xSemaphoreCreateMutex`, startuje WOLNY – bez początkowego `Give`, dziedziczenie priorytetu);
sygnalizacja (Give z innego taska / ISR) = semafor binarny / zliczający. Mutex: Give tylko przez task-właściciela (inaczej `configASSERT` w `xTaskPriorityDisinherit`), nie w ISR.
Początkowe `Give` po utworzeniu – usunięte we wszystkich miejscach.
- **STM32 szyna I2C (`i2cMaster`, taski `i2cTransmit`, `i2cReceive`, `initTasks`/`isDeviceReady`):** `handle_i2cBinarySemaphore` → `handle_i2cBusMutex`, metody `i2cMasterSemaphoreTake/Give()` → **`i2cMasterMutexTake/Give()`** (`comunication_i2cEngine.{h,cpp}`, `tasksFunctions.cpp`; także komentarze i zakomentowany kod, w tym `comunication_esp32i2cComunicationDriver.h:43-44`).
- **STM32 licznik timeoutu menu peryferiów (`radioMenu`, taski `RadioMenu`, `periTimeout`):** `peripheryMenu_TimeoutCounterSemaphore` → `peripheryMenu_TimeoutCounterMutex` (`menu_radioMenu.{h,cpp}`).
- **STM32 zawieszanie taska timeoutu (`radioMenu`, taski `RadioMenu`, `periTimeout`):** `peripheryMenu_TaskSuspendAllowedSemaphore` → `peripheryMenu_TaskSuspendAllowedMutex` (`menu_radioMenu.{h,cpp}`, `tasksFunctions.cpp`). Usunięte martwe bloki `if (eTaskGetState(...) == eSuspended) { Give }` w `menuFunction_returnForEqualizerMenu()` i `menuFunction_volButShortPressed()`.
  **ZASADY, KTÓRE MUSZĄ ZOSTAĆ (inaczej zakleszczenie – „ratunek” Give z innego taska przy mutexie niemożliwy):** (a) task timeoutu bierze mutex tylko na chwilę (`tasksFunctions.cpp` ~162-165) i ZAWSZE go oddaje przed czymkolwiek innym; (b) task menu zawiesza task timeoutu (`vTaskSuspend`) TYLKO trzymając ten mutex. Kolejność blokad stała: TaskSuspend → licznik.
- **ESP32 taśma WS2812 (`LEDS_BACKLIGHT`, taski `Leds control`, `Backlight control`):** `handlerMutex_ledDisplay_Backlight` teraz naprawdę mutex; metody `SemaphoreTake/Give()` → **`MutexTake/Give()`** (`Leds_backlight.{h,cpp}`, `tasksFunctionsLeds.cpp`, zakomentowany blok `tasksFunctions.cpp:316-462`). Oba taski LED zawieszają się dopiero PO `MutexGive()`. Blokada potrzebna (taski bez przypisania do rdzenia). Alternatywa (NIE teraz): jeden task-właściciel taśmy + kolejka żądań.
- Bez zmian (poprawne): STM32 semafor zliczający INT od ESP32 (sygnalizacja z EXTI); ESP32 `portMUX_TYPE s_i2cTxStateMux` (sekcja krytyczna z ISR); ESP32 `xI2CMasterMutex` (już mutex).

### Wyścig `pRadioMenu` z ramkami klawiatury przy starcie STM32 (2026-11-25, commit `2a6247dd`)
- Task parsera (`tskIDLE_PRIORITY + 1`) startuje przed ustawieniem `pRadioMenu` (`tasksFunctions.cpp` ~211 vs ~217). `radioMenu` nie da się utworzyć przed taskami (konstruktor startuje urządzenie → LED przez kolejkę TX).
- `parserFunction::keyboardToRadioMeny()` (`comunication_esp32i2cComunicationDriver.cpp` ~393): przy `pRadioMenu == nullptr` ramka odrzucona z logiem, bez `assert`; `pData` zwalnia task parsera.
- Przegląd podobnych wyścigów w STM32 i ESP32 – brak innych (EXTI ma guard `esp32I2cInitialised && pESP32 != nullptr`; ESP32 tworzy wszystkie obiekty przed taskami; callbacki BT z guardem `instance == nullptr`).
- Odrzucone: tylko ramka „STM32 gotowy” (przepełnienie kolejki TX ESP32), rozdzielenie konstruktora `radioMenu` (za duża zmiana).

### Kolejność obiektów urządzeń w `initTaskFunctions()` (2026-11-24, PRIORYTET 1 krok 1)
- `hmiLedsObject` i `stepperMotorObject` przeniesione zaraz za `pESP32`, przed `btAudioObject` (sama kolejność, bez zmiany zachowania).

### Obiekty klas z `new` na `static` (2026-11-23, commit `598a396d`)
- Zakres TYLKO obiekty tworzone w STM32 `tasksFunctions.cpp` (`pPrintf`, `pi2cMaster`, `pESP32`, `pBtAudio`, `pHmiLeds`, `pStepperMotor`, `pRadioMenu`), ESP32 `tasksFunctions.cpp` (`p_i2cSlave`, `pSTORAGE`, `pLedDisplay`, `p_i2cMaster`, `p_MCP23008`, `pMotor`) i ESP32 `app_main.cpp` (`klawiatura`). NIE ruszane: `new` wewnątrz klas i dynamiczne bufory danych.
- Obiekt `static` lokalny w funkcji + globalny wskaźnik `pX = &obiekt`; `static` KONIECZNE (STM32 `startUpTask()` z `main()` przed `osKernelStart()`, `startUpTask_initTaskFunctions` usuwa się sam). Martwe `assert(pX)` usunięte. NIE obiekty globalne (konstruktor przed `main()`).
- Kolejność tworzenia bez zmian – konstruktor obiektu `static` wykonuje się w miejscu deklaracji; `radioMenu` musi zostać po taskach I2C i po `pHmiLeds`/`pStepperMotor`.

### STM32 – odbiór ramek stanu BT z ESP32 (2026-11-23, commit `886d11e0`)
- Stan BT: typ `btAudioState` + pole `radioStruct.audioDevices.bluetooth` (`menu_radioMegaStruct.h`); pisze WYŁĄCZNIE `btAudioDevice`.
- Klasa `btAudioDevice` (`device_btAudio.{h,cpp}`): konstruktor dostaje wskaźnik do `radioStruct.audioDevices.bluetooth` (stan startowy OFF / `highZenabled` / DISCONNECTED / STOPPED), `processReceivedData(i2cFrame_btAudio*)` – `switch` po `BT_SUBCOMMAND_STATE_*`, zapis + log, nieznany → `assert(0)`.
- **Konwencja nazw:** `is...()` (`isDeviceOn`, `isConnectionState`, `isPlayStatus`, `isI2sPinsState`) = OD RAZU ostatni stan z lokalnej struktury; `get...()` = (do zrobienia, 4.3) tylko żądanie do ESP32.
- Parser: `case I2C_COMMAND_GROUP_BTAUDIO` → `parserFunction::btAudioToBtAudioDevice()` → `pBtAudio->processReceivedData()` (`extern pBtAudio`, jak klawiatura). **Przetwarzanie w locie – bez kolejki i taska**; w parserze TYLKO zapis stanu i log, nic blokującego; reakcje na zmianę stanu – w menu (4.4).
- `pBtAudio` tworzony przed taskiem parsera.

### ESP32 – Bluetooth `bt_audio_sink` (2026-11-21/22)
Plik: `HMI_and_bluetooth/main/bt_audio/bt_audio.{h,cpp}`.
- **`btConnectionState`** (prywatna struktura) – cały stan BT: `btAudioDeviceOn_Off`, `highZstateState` (4 stany pinów I2S), `onConnCallbackStates`, `onAVRCPlayStatusCallbackStates`, `audioState`, `sampleRate`, `peerName`, `peerAddress`, `avrcConnected`, `volume`, `playPosMs`, `title/artist/album`.
- **Callbacki** biblioteki = prywatne metody statyczne (dostęp przez `static bt_audio_sink* instance`). Callback **tylko zapisuje do struktury i woła metodę wysyłającą**.
- **Publiczne metody wysyłające ze struktury** (gotowe pod żądania STM32): `sendToMasterDeviceOnOffState()`, `sendToMasterConnectionState()`, `sendToMasterAVRCPlayStatus()`, `sendToMasterI2sPinsState()`. Ramki zerowane (`= {}`).
- **`setI2sPinsState()`** – jedyne miejsce zmiany stanu pinów (i2sState + struktura + wysyłka).
- **On/Off:** sink i I2S tworzone RAZ (pierwsze On), potem `start()` / `end(false)`; `delete` tylko w destruktorze (biblioteka trzyma globalne wskaźniki na sink). Guardy podwójnego On/Off.
- **Off:** `end(false)` → `esp_bt_gap_set_scan_mode(NON_CONNECTABLE, NON_DISCOVERABLE)` → do STM32 brakujące DISCONNECTED / STOPPED → zerowanie danych sesji (peerAddress/peerName zostają) → `i2sNotConfigured` → **high-Z** → `highZenabled` → **OFF** (high-Z ZAWSZE przed OFF – wspólna szyna I2S do DAC).
- **On:** high-Z off → `i2sNotConfigured` → `begin(cfg)` → `i2sConfigured` → `start()` → ON → migawka (połączenie, odtwarzanie, piny).
- **Konstruktor:** high-Z jako PIERWSZE (wymóg sprzętowy), potem `btAudioDeviceOff()` (STM32 dostaje OFF).
- **Auto-reconnect:** tylko podczas On. `BluetoothA2DPSinkExt` przywraca adres ostatniego telefonu przed `start()` (bo `end()` czyści go w NVS). `start()` czeka 1000 ms (`reconnect_delay`).
- **Guardy komend AVRC** (`btAudioPlay/Stop/Pause/Next/Previous/FastForward/Rewind`) – nic nie robią przy BT wyłączonym.
- **Protokół:** wspólny `i2sPinStates : uint8_t` + `static_assert` w `comunicationStructures.h`. Subcommandy STANU BT (ESP32 → STM32; 2026-11-23 zmiana nazw i numeracji, commit `886d11e0` – **wymaga wgrania OBU firmware'ów**): `BT_SUBCOMMAND_STATE_DEVICE_ON_OFF 0x00`, `BT_SUBCOMMAND_STATE_CONNECTION 0x01`, `BT_SUBCOMMAND_STATE_AVRC_PLAY_STATUS 0x02`, `BT_SUBCOMMAND_STATE_I2S_PINS 0x03` (zakomentowany `BT_SUBCOMMAND_STATE_AUDIO 0x04`). `#define` – DUŻYMI LITERAMI z `_`.
- Profil rozmów (HFP) wyłączony w `sdkconfig`. GAP musi zostać (bez niego nie ma A2DP).

### Asercje (2026-11-21, oba projekty)
Wszystkie `assert(x = new …)`, `configASSERT(xTaskCreate(…))`, `assert(!esp_fun(…))` przepisane na: operacja → `assert(wynik)` / `== pdPASS` / `err == ESP_OK`. Uwaga: w ESP-IDF `assert` przy NDEBUG i tak wykonuje wyrażenie; na STM32 (newlib) – NIE, stąd zmiana.
