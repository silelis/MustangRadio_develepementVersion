# KONTEKST: Mustang Radio – ESP32 (HMI + Bluetooth) ↔ STM32 (radio, menu)

> **Dla Claude:** przeczytaj cały plik, zanim cokolwiek zrobisz. Co jest do zrobienia, zasady pracy, na końcu fakty z rzeczy zrobionych, potrzebne dalej (sekcja **ZROBIONE**).
> Numery linii są orientacyjne – przed każdą zmianą przeczytaj aktualny plik.
> Stan na: **2026-12-07** – gałąź `poprawa-i2c`; synchronizacja łącza STM32 ↔ ESP32: **S1, S2, M1, S3, R1, R2, S4a zrobione i przetestowane, S4b1, P1b zrobione; następny S4b1a / S4b2**.
> **CZYM SIĘ TERAZ ZAJMUJEMY (2026-12-07):** synchronizacja łącza STM32 ↔ ESP32 (sekcja BIEŻĄCE). S1, S2, M1 (ReturnInit peryferiów), S3 (keep-alive + re-init po UP na STM32), R1/R2 (kod łącza w osobnych klasach `esp32Link` / `stm32Link`) zrobione i przetestowane. **S4a (power off STM32), S4b1 (ESP32: timer keep-alive → DOWN, lokalny power off przez MCP23008 GP1) i P1b (zakleszczenie szyny MCP23008 w kodzie silnika) zrobione i przetestowane. Następne: S4b1a (high-Z I2S + BT Off przy DOWN), S4b2 (karuzela), opcjonalnie P1a.** Potem S4b2 (karuzela) → S4b3 (jakość łącza: błędy wysyłki i CRC z rzędu → DOWN) → S4c → S5 → scalenie do `main`. **Bluetooth (sterowanie ze STM32) – osobny wątek/gałąź po scaleniu, osobny plik `KONTEKST_BLUETOOTH.md`.**
> Lokalne, niecommitowane: log IDE (`languageServers-log`). Testy sprzętowe robi Claude (procedura w sekcji 1) – IDE muszą być ZAMKNIĘTE.
> Plik odchudzony 2026-12-05 (usunięte zamknięte tematy). Pełne wcześniejsze wersje: historia gita tego pliku (np. `git show 235d0220:KONTEKST_MUSTANG_RADIO.md`); stary kontekst I2C: `git show 887b0444:KONTEKST_I2C_ESP32_STM32.md`.

---

## !!! BIEŻĄCE – SYNCHRONIZACJA ŁĄCZA STM32 ↔ ESP32 + keep-alive (schemat zaakceptowany 2026-12-05)

**Cel (wymagania użytkownika):** start w dowolnej kolejności (ESP32 pierwszy / STM32 pierwszy); STM32 odporny na śmieci na I2C/INT przy programowaniu / restarcie ESP32; ESP32 wie, że STM32 się przekręcił.
**Powód:** po zmianie na jedną ramkę 32 B (ZROBIONE) nie ma faz do rozsynchronizowania; zostaje: czy druga strona żyje i czy się nie zrestartowała.
Panic ESP32 przy starcie z BT (`TIMEOUT_IN_TRANSMITION`, `assert` w `i2c_engine_slave.cpp` ~604) = pierwszy impuls INT ESP32 trafia w okno, w którym STM32 jeszcze ignoruje INT (`esp32I2cInitialised == false`, STM32 czeka `ESP32_READY_SETTLE_MS` po pingu); BT przy starcie wrzuca ~11 ramek naraz. Dziś obejście: `vTaskDelay(100)` w `app_main.cpp` (~144) przed `bt_audio_sink`.

- **Ramki `I2C_COMMAND_GROUP_SYSTEM`** (ZROBIONE w S1): `i2cFrame_system` = nagłówek + `systemStruct` (podkomenda + unia `systemUnion`; pole `linkData`: `senderBootId`, `echoBootId`); kolejne komendy systemowe (np. power off) – kolejne pola unii i kolejne `case` w `SystemFrameParser()` po obu stronach.
  `SYSTEM_I2C_SYNC 0x01` (STM32 → ESP32), `_SYNC_ACK 0x02`, `_KEEPALIVE 0x03` (STM32 → ESP32), `_KEEPALIVE_ACK 0x04`. Boot ID: losowe 16 bit przy starcie (STM32 – RNG, ESP32 – `esp_random()`), 0 = nieznany; `echoBootId` w ACK = boot ID z ramki, na którą odpowiada (stare ACK odrzucane).
- **Inicjuje zawsze STM32** (master). **Czasy (zmiana 2026-12-06):** `KEEPALIVE` co **1 s**; STM32 → DOWN po **5 kolejnych brakach** `KEEPALIVE_ACK` (~5 s); ESP32 → DOWN po 5 okresach (~5 s) bez `KEEPALIVE`; `SYNC` w DOWN co 1 s (`I2C_LINK_SYNC_PERIOD_MS`). Wszystkie czasy jako `#define`. **Logi:** NIE logować pojedynczych `KEEPALIVE`/`KEEPALIVE_ACK` – tylko zmiany stanu (UP/DOWN, restart drugiej strony) i braki odpowiedzi; odrzucone ramki – podsumowanie co 1 s.
- **Stan łącza = struktura `i2cLinkControl` w obiekcie łącza** (od R1/R2: STM32 `esp32Link`, ESP32 `stm32Link`; wcześniej w obiektach I2C): stan DOWN/UP, własny boot ID, boot ID drugiej strony, licznik braków, czas ostatniego keep-alive + **grupa zdarzeń FreeRTOS z bitem `I2C_LINK_UP`**.
  STM32: task `i2cLink` tylko woła `pESP32->linkSupervise()`. ESP32: timer/mały task co okres (wiek `KEEPALIVE`, karuzela w DOWN); `*_ACK` wysyła parser ESP32 (`linkSendSystemFrame()`).
- **Wstrzymanie tasków do UP – w samych taskach, przed `while`:** `xEventGroupWaitBits(..., I2C_LINK_UP, ..., portMAX_DELAY)`. ESP32: start BT (`bt_audio_sink` + `btAudioDeviceOn()` w `app_main`) czeka na bit → przy starcie nie leci żadna ramka BT. STM32: task menu (`manageRadioButtonsAndMenu`) czeka na bit. NIE czekają: klawiatura ESP32 (POWER w DOWN), taski I2C.
- **Bramka w JEDNYM miejscu wysyłki/odbioru po każdej stronie:** w DOWN tylko ramki `SYSTEM`. ESP32 `i2cSendDataToTransisionQueue()` – inne odrzucane (`delete[] pData`, `pdFALSE`); STM32 task wysyłki – inne odrzucane (`pData` zwalnia task jak dziś), odbiór przyjmuje tylko `SYSTEM`. Konstruktory wysyłające LED przy starcie bez zmian – ramki odpadną na bramce.
  ESP32 w DOWN: klawiatura odrzucana od razu; BT = informacja o STANIE → nic do kolejki, po UP jedna migawka (`sendToMaster*()`). Uwaga: `bt_audio.cpp` `sendToMaster*()` (~49/58/67/76) mają `assert(frameQueued == pdTRUE)` → przy bramce / pełnej kolejce panic – w S2 nie wysyłać w DOWN (stan jest w strukturze), a `assert` → log i pominięcie (`pData` zwalnia `QueueSend`).
- **Po (ponownym) UP** z nowym boot ID ESP32 (restart / reset / programowanie ESP32): STM32 **koniecznie wykonuje init i post-init aktywnego urządzenia** (`deviceInit()` itd.) – diody, silnik itd. się zgadzają. Nowy boot ID STM32 → ESP32 wysyła migawkę stanu BT.
- **Zerwanie łącza w trakcie transmisji – minimalna obsługa błędów już w krokach S:** błąd transportu (STM32: NACK, szyna zajęta, timeout DMA; ESP32: timeout wysyłki) → log, odrzucenie ramki (`pData` wg mapy niżej), zgłoszenie do nadzoru łącza; kolejne błędy → DOWN → `SYNC` → re-init. ESP32 dodatkowo: reset TX FIFO + `idle` (bez tego wysyłka stoi na zawsze; przy ramkach 32 B ring buffer jest wtedy pusty – wystarczy reset sprzętowego FIFO, potwierdzić na sprzęcie). STM32 przy DOWN: zerować stan odbioru i semafor zliczający INT.
- **Linie power off (ustalone 2026-12-06, schemat `01 Hardware - developement/08 All_togother`):** obie sterują tym samym podtrzymaniem zasilania (`PS_Sustain`, przekaźnik K1). **STM32: PA0 = `PS_Sust_STM32`** (skonfigurowany w CubeMX 2026-12-06, w commicie M1+S3: `GPIO_Output`, Push-Pull, **Pull-down** (NIE pull-up), output level **Low**, speed Low; `main.h`: `PS_Sust_STM32_Pin` / `PS_Sust_STM32_GPIO_Port`, `gpio.c`; na razie nieużywany w kodzie). **ESP32: MCP23008 GP1** (`POWER_SUPPLU_SUSTAIN_MASK (1<<1)`, `radioPowerOff()`). **Polaryzacja: High = wyłączenie, Low / wysoka impedancja = podtrzymanie** (`MCU_PS_SUSTAIN` → R6 1k → D8 → baza Q2, R7 10k do masy trzyma Q2 zatkany; Q2 otwarty ściąga bazę Q1 → K1 puszcza). Przy resecie / programowaniu STM32 pin wisi – radio trzyma R7; wewnętrzny pull-up (~40k) otwierałby Q2 na granicy – nie używać.
- **Procedura power off (ustalenia użytkownika 2026-12-06):** na KAŻDYM chipie **osobny plik `.h` + `.c/.cpp` z JEDNĄ funkcją power off**. STM32 (kolejność): DestroyInit bieżącego menu – jeśli `curretDevice != audioDevices` (peryferia), to DestroyInit peryferium I bieżącego urządzenia audio → **jeśli łącze UP:** przesłanie danych do zapisania w NVS ESP32 (docelowo; komenda do ustalenia) → na końcu PA0 = High. ESP32: GP1 = 1.
- **Akcja STM32 przy DOWN (po 5 brakach) – S4c:** wersja **Debug**: log (ew. `assert`) – żeby wgrywanie / debug ESP32 nie wyłączało radia; wersja **Release**: log i power off (funkcja z S4a; bez NVS, bo łącze DOWN). **Czas do power off NIE 3-5 s** – ESP32 musi zdążyć się zbootować (z logów: od resetu do `link UP` ok. 1,5-2 s) + kilka ponowień `SYNC`; osobny `#define` (propozycja: kilkanaście-30 s w DOWN, do ustalenia przy diffie S4c). Miejsce na `//todo: reset ESP32 linią GPIO (HW do dorobienia) – N prób; jeśli nie pomoże – power off`.
- **ESP32 w DOWN (S4b):** karuzela kolorów na 3. diodzie (`errorLed`, R → G → B → biały …; „fałszywe” ramki `i2cFrame_hmiLeds` do kolejki LED – `pLedDisplay->QueueSendDataToLedTask`, jak parser przy `I2C_COMMAND_GROUP_LEDS`). **ESP32 NIGDY nie wyłącza się sam** – w DOWN tylko użytkownik: długie POWER (`POWER_ON_OFF_LONG_RELEASED`, `0xfe`) → lokalny power off (GP1). **W UP** długie POWER idzie jak dziś do STM32, a STM32 wykonuje całą procedurę (S4a). Po powrocie łącza karuzela znika, stan diod przywraca ReturnInit ze STM32.
- **Kroki (każdy z testem na sprzęcie):**
  - **S1 – ZROBIONE i PRZETESTOWANE** (ZROBIONE).
  - **S2 – ZROBIONE i PRZETESTOWANE 2026-12-06** (ZROBIONE). Ograniczenie do S3: restart samego ESP32 przy działającym STM32 → ESP32 czeka w DOWN (STM32 nie ponawia `SYNC`).
  - **M1 – ZROBIONE i PRZETESTOWANE 2026-12-06** (ZROBIONE).
  - **S3 – ZROBIONE i PRZETESTOWANE 2026-12-06** (ZROBIONE).
  - **R1 / R2 – ZROBIONE i PRZETESTOWANE 2026-12-06** (ZROBIONE): kod łącza wydzielony z klas I2C do `esp32Link` (STM32) i `stm32Link` (ESP32). **Logika S4b/S4c trafia do tych klas, nie do transportu.**
  - **S4 – podzielone na mniejsze kroki (decyzja 2026-12-06), każdy z testem:**
    - **S4a – ZROBIONE i PRZETESTOWANE 2026-12-07:** STM32 `device_powerOff.h/.cpp` – `radioPowerOff(pMenu, reason)` (friend `radioMenu`): flaga `isRadioPowerOffInProgress()` (parser odrzuca klawisze i klawisz wirtualny) + `xQueueReset` kolejki menu → natychmiastowy timeout peryferiów (`menuFunction_returnForEqualizerMenu`) → DestroyInit audio → przy łączu UP `todo` NVS (`isEsp32LinkUp()` w `tasksFunctions.cpp`) → czekanie na pustą kolejkę TX (max `POWER_OFF_TX_EMPTY_TIMEOUT_MS` 1000) + mutex szyny + `POWER_OFF_FLUSH_DELAY_MS` 100 → PA0 = High → przy zasilaniu z USB/ST-Link log `power still on` i task menu stoi. Test: power off z audio i z peryferiów ✅, klawisze odrzucane ✅. **Uwaga sprzętowa:** przy ESP32 na USB STM32 jest zasilany wstecznie, PA0 zostaje High i radia nie da się włączyć, dopóki nie wyjmie się USB (normalne na stole; ewentualnie później: w gałęzi `power still on` po kilku s PA0 = Low + reset). Część ESP32 (plik power off, poprawka `radioPowerOffInSecond()`) przeniesiona do S4b1 / później.
    - **S4b1 – ZROBIONE i PRZETESTOWANE 2026-12-07:** ESP32 – timer keep-alive w `stm32Link` (`I2C_LINK_KEEPALIVE_TIMEOUT_MS` 5000, restart przy każdym SYNC / KEEPALIVE, po upływie `setDown("no KEEPALIVE from STM32")`); powrót do UP – istniejący `handleSync`. Nowy `main/powerOff/powerOff.h/.cpp` – `radioPowerOff(reason)` (log, `pMotor->radioPowerOff()` = MCP23008 GP1, przy zasilaniu z USB log `power still on`). Istniejąca ścieżka awaryjna (`keyboardQueueParameters_isEmergencyResetRequired`, `tasksFunctions.cpp` ~202: klawisz niewysłany → długie POWER `'b', 0xfe` → power off) woła nową funkcję – w DOWN bramka odrzuca klawisze, więc długie POWER wyłącza lokalnie bez I2C do STM32. Komentarze przy `txErrorsInRow` / `reportTxError`: dziś tylko log (S4b3).
      **Poprawka po teście (2026-12-07):** ESP32 w DOWN po utracie łącza NIE odpowiada na KEEPALIVE (STM32 wznowiony po zatrzymaniu uważał łącze za UP, nie wysyłał SYNC – ESP32 zostawał w DOWN na stałe); STM32 po 5 brakach → DOWN → SYNC → UP + ReturnInit (~6 s). Po starcie ESP32 (`peerBootId == 0`) odpowiada jak dotąd – szybkie wykrycie restartu ESP32.
      **BT przy DOWN i przy lokalnym power off ESP32: od razu high-Z pinów I2S + BT Off** (ustalenie 2026-12-07, ochrona wspólnej szyny I2S → DAC, gdy STM32 przełączy się na inne źródło) – szczegóły i sposób wykonania: `KONTEKST_BLUETOOTH.md`, 1.0; do decyzji, czy w S4b1, czy osobnym krokiem.
    - **P1b – ZROBIONE i PRZETESTOWANE 2026-12-07 (zakleszczenie szyny MCP23008, znalezione w teście S4b1):** przyczyna – `stepperMotorDataParser` (task „Stepper morot”) zawieszał Z ZEWNĄTRZ (`vTaskSuspend`) taski `StepMotMov` / `StepMotCalib` w dowolnym momencie, także w trakcie transakcji I2C do MCP23008 → zawieszony task trzymał blokadę szyny (i `bus_lock_mux` sterownika IDF) na zawsze → silnik, `isPositionReached()` i power off ESP32 czekały bez końca (diagnoza: backtrace tasków przez J-Link + gdb `thread apply all bt`). Drugi błąd: zmiany OLAT jako osobne `readOLAT()` / `writeOLAT()` – krok silnika nadpisywał GP1 (power off za drugim razem). Poprawka: taski silnika zawieszają się SAME (`vTaskSuspend(NULL)` poza transakcją), parser tylko je wznawia (co 10 ms); nowe `MCP23008::updateOLAT(set, clear, toggle)` – odczyt + zmiana + zapis pod JEDNĄ blokadą (błąd odczytu = bez zapisu); `enable/disableStepperMotor`, `setDirection`, `makeStep`, `radioPowerOff` (zwraca `esp_err_t`, `powerOff.cpp` loguje `FAILED`) używają `updateOLAT`. Test: silnik w normalnej pracy ✅, power off ESP32 przy DOWN 3/3 za pierwszym razem ✅.
    - **P1a – opcjonalnie (propozycja użytkownika 2026-12-07):** power off ESP32 „na chama” z pominięciem sterownika I2C – piny SDA/SCL MCP23008 jako GPIO (odłączenie peryferium), 9 impulsów SCL + STOP, bit-bang zapisu OLAT = tylko GP1; sterownika nie przywracać. Zapasowa ścieżka, gdyby szyna zablokowała się z innego powodu (przez sterownik IDF się nie da – zawieszona transakcja trzyma jego `bus_lock_mux`).
    - **S4b2:** ESP32 – karuzela kolorów na 3. diodzie w DOWN (R → G → B → biały), po UP stan diod odtwarza ReturnInit ze STM32; nowy boot ID STM32 → migawka BT (ew. wątek BT).
    - **S4b3 – jakość łącza (ustalenia 2026-12-07):** błędy liczone „z rzędu” też przełączają łącze w DOWN (po stronie, która je wykryła); automatyczny power off decyduje TYLKO STM32 (S4c), ESP32 – wyłącznie długie POWER od użytkownika w DOWN.
      - **ESP32 `txErrorsInRow` ≥ `I2C_LINK_TX_ERRORS_TO_DOWN` (propozycja 3)** → DOWN (`STM32 not reading`): działa tylko kierunek STM32 → ESP32 (KEEPALIVE dochodzi, ale STM32 nie czyta ramek ESP32 – np. linia INT, zawieszony odbiór). **Powrót do UP dopiero po ODCZYTANYM przez STM32 `SYNC_ACK`** (`reportTxSuccess` ramki SYSTEM), nie po samym odebraniu SYNC – inaczej łącze skacze DOWN/UP. STM32 w tym scenariuszu nie dostaje `KEEPALIVE_ACK` → DOWN → S4c.
      - **Błędy CRC z rzędu ≥ N (propozycja 5), obie strony:** pojedynczy błąd – ramka odrzucona + log (jak dziś). Dziś: STM32 `esp32CrcSumCounterError` liczy i loguje, limit `esp32CrcSumCounterError_MAX = 5` NIEUŻYWANY; ESP32 `i2cMasterCrcSumCounterError` – po 8 błędach `assert` → restart ESP32 (`tasksFunctions.cpp` ~665, groźne przy śmieciach z programowania STM32).
        - **STM32 (ramki od ESP32):** `pESP32Link->setDown("CRC errors from ESP32")` → bramki tylko SYSTEM, kasowanie zaległych INT, SYNC co 1 s → ESP32 odpowiada `SYNC_ACK`; poprawne CRC → UP + ReturnInit; błędy trwają → zostaje DOWN → S4c (Release: power off PA0 po dłuższym DOWN, Debug: log).
        - **ESP32 (ramki od STM32):** DOWN (`CRC errors from STM32`) ZAMIAST `assert` → bramka odrzuca klawisze, karuzela (S4b2), długie POWER → lokalny power off (GP1); pierwszy SYNC z poprawnym CRC → UP. W tym czasie STM32 nie dostaje poprawnych odpowiedzi → sam DOWN → S4c.
      - **Logi (wymóg użytkownika 2026-12-07):** timeouty i błędy CRC – oprócz liczenia ZAWSZE log na UART, po obu stronach (STM32 i ESP32); przy S4b3 sprawdzić, czy ESP32 loguje błędy CRC (`tasksFunctions.cpp` ~665 – dziś tylko licznik + `assert`), jeśli nie – dodać.
      - Progi jako `#define`. Liczniki później przejmie `i2cErrorHandler()` (pełna obsługa błędów), ale przełączanie łącza w DOWN gotowe wcześniej.
    - **S4c:** STM32 – akcja przy DOWN (Debug: log/`assert`, Release: log + power off po dłuższym czasie, `//todo` reset ESP32 GPIO).
    - Test: reset i zatrzymanie każdej ze stron w trakcie pracy, power off z menu audio i z peryferiów.
  - **S5** – usunięcie obejść czasowych (`vTaskDelay(100)` w `app_main.cpp`, ewent. `esp32I2cInitialised` / `ESP32_READY_SETTLE_MS` / pętla pingu) – za zgodą użytkownika.
  - Potem: pełna obsługa błędów (niżej).

### USUWANIE `assert` – mapa `pData` i stanu (przegląd 2026-12-05; zasada 13)
Po usunięciu `assert` kod ZA nim zaczyna się wykonywać – przy każdym sprawdzić: kto zwalnia `pData`, czy nie ma podwójnego zwolnienia, czy stan wraca do `idle`.
- **WYCIEK:** ESP32 parser `i2cReceivedDataParser` (`tasksFunctions.cpp`), `case I2C_COMMAND_GROUP_NVS: assert(0);` – `pData` NIE zwalniane (inaczej niż `default` i błąd CRC) → przy usuwaniu dodać `QueueDeleteDataFromPointer(parsingData)`.
- **ZAWIESZENIE stanu:** ESP32 `i2cSlaveTransmit` `timeoutInTransmition` / `errorInTransmition` – `pData` zwalniane, ale stan nie wraca do `idle` (S2); ESP32 ISR `i2c_slave_rx_done_callback` (`assert(queueSendResult == pdTRUE)`) – zgubione zdarzenie i nieuzbrojony odbiór; STM32 `esp32I2cIntrrruptRequest` (`default`) – stan `errorpackageDataInReception` nie wraca do `idle` (S3).
- **Bezpieczne (`pData` zwalniane bez `assert`):** ESP32 `i2cSendDataToTransisionQueue`, `i2cSlaveReceive`, błąd CRC i `default` w parserze, `sendToMaster*()` (`QueueSend`), kolejki LED/silnika; STM32 `masterReceiveData`, `masterTransmitData` (zwalnia task TX), `parseReceivedData` `default`, budowanie ramek LED/silnika, nieznany adres w taskach TX/RX.
- Znane: STM32 `tasksFunctions.cpp` task TX sprawdza `pData == nullptr` dopiero PO wysłaniu.
- Parser ESP32: `pData` ramki zwalniany w tej gałęzi `switch`, w której kończy się jej życie (`case SYSTEM` – zaraz po `SystemFrameParser()`; LED/silnik przekazują `pData` dalej) – NIE jednym `delete` po `switch`.

### PÓŹNIEJ – pełna obsługa błędów I2C (ustalenia użytkownika 2026-12-05)
1. **STM32: JEDNA metoda `i2cMaster::i2cErrorHandler(addr7, i2cErrorType, halError)`: `switch` po adresie I2C, w `case` adresu drugi `switch` po rodzaju błędu** (przyszłe slave'y: si468x, TDA741x, 24C16 – nowy `case`). Błędy szyny w każdym `case` → wspólna metoda prywatna (np. `i2cBusRecovery()`; do potwierdzenia). Log UART + liczniki [adres][błąd] (własny mutex). Błędy szyny zgłasza task trzymający mutex szyny; handler mutexu szyny NIE bierze.
2. **ESP32: JEDNA metoda `i2cErrorHandler()`**, zewnętrzny `switch` po roli: slave dla STM32 (I2C0) / master dla MCP23008 (I2C1). Błędy z ISR – tylko flaga/licznik, zgłasza task.
3. **Handler ZWRACA akcję (`i2cErrorAction`), wykonuje ją WYWOŁUJĄCY** (właściciel `pData` i stanu). Enumy (`typedef enum : uint8_t`, wspólny plik): `i2cErrorType` (szyna: NACK, BUSY, STALL, BERR, ARLO, OVR, DMA, START; protokół: zła długość, długość ≠ grupa, CRC, nieznana komenda, timeout, zły stan, brak pamięci, pełna kolejka, nieznany adres), `i2cErrorAction` (RETRY, DROP_FRAME, RESYNC_DEVICE, BUS_RECOVERED, DEVICE_OFFLINE, FATAL).
4. **Logi na UART** (STM32 `pPrintf`, ESP32 `printf`).
5. **Liczniki błędów z rzędu** (ESP32 `txErrorsInRow`, CRC po obu stronach – od S4b3 przełączają łącze w DOWN) – wejścia handlera; akcje po N błędach (np. czyszczenie kolejki TX, RESYNC_DEVICE) do ustalenia.
   Kroki: szkielet handlera bez zmiany zachowania (FATAL = log + `assert`) po obu stronach → zamiana `assert(0)`/`//todo`; walidacja `header.dataSize == sizeof` ramki grupy (DROP_FRAME) po obu stronach; ESP32: liczba odebranych bajtów z `rx_fifo_end_addr` zamiast długości z nagłówka (w `rx_data.data` mogą być stare bajty);
   STM32 szyna: NACK → ponowienie N razy; BUSY/STALL → `I2C_Master_Abort()` + odzyskanie szyny (9 impulsów SCL + STOP na PB8/PB9 jako GPIO) + `HAL_I2C_DeInit/Init`; `I2C_MASTER_STALL_ASSERT_MS` 10 s (trzyma mutex szyny) → kilkadziesiąt ms; wynik `setI2cAdressToAdressQueue()` (dziś ignorowany) → handler.
6. Miejsca `assert` do objęcia: STM32 `comunication_i2cEngine.cpp` (BUSY/START/STALL, `ping()`), sterownik ESP32 (TX/RX), nieznany adres w taskach (`tasksFunctions.cpp`); ESP32 parser, ISR (pełna kolejka), `i2c_engine_master.cpp` (MCP23008).
7. **Pytanie otwarte:** błędy programu (brak pamięci, za długa ramka, nieznany adres w kodzie) też przez handler z akcją FATAL (log + `assert`)? (rekomendacja: tak).
- Później: zapis STM32 → ESP32 może przepaść bez śladu (okno nieuzbrojonego odbioru ESP32, STM32 dostał ACK) – potwierdzenia / odświeżanie stanu; `case` si468x / TDA741x / 24C16.
- **Po pełnej obsłudze błędów I2C: migracja ESP32 na ESP-IDF 6.2** (decyzja użytkownika 2026-12-06) – szczegóły i warunek w sekcji 5.

---

## 0. Zasady pracy z użytkownikiem (OBOWIĄZKOWE)

1. **Nigdy nie zmieniaj kodu z własnej inicjatywy.** Kolejność: ustalenia (tylko otwarte kwestie) → plan → **krok: co i dlaczego + diff w czacie (ścieżka + numery linii)** → wyraźna akceptacja → dopiero wtedy edycja.
2. **Krok po kroku:** jedna logiczna zmiana = jeden krok = osobna akceptacja. **Każdy krok kończy się stanem do wgrania i testu na sprzęcie** (lista testu, czekać na wynik).
3. **Akceptacja musi być jednoznaczna** („akceptuję”, „zatwierdzam”, „tak, wprowadź krok X”, „zrób krok X”). „Poprawmy to”, „dodaj X” = dopisanie do planu, **NIE akceptacja diffa**.
4. **Nie usuwaj kodu bez pytania** (także „duplikatów”). Zakomentowany kod użytkownika zostaje. Kod, który przestaje być potrzebny w ramach kroku – usunąć (bez martwych resztek), ale powiedzieć to w opisie kroku.
5. Problemy zauważone przy okazji – **zgłaszaj, nie poprawiaj**.
6. Reużywaj istniejący kod; styl jak w otoczeniu (taby, komentarze po polsku), porządna dokumentacja nowych metod (`@brief` na STM32, blok `/*--- … Parameters/Returns ---*/` na ESP32).
7. Asercje: **operacja zawsze poza makrem, w `assert`/`configASSERT` tylko sprawdzenie wyniku** (w ESP-IDF `assert` przy NDEBUG wykonuje wyrażenie, na STM32 – NIE).
8. Spójność STM32 ↔ ESP32: enumy w ramkach I2C jako `typedef enum : uint8_t` we wspólnym pliku; komendy jako `#define` DUŻYMI LITERAMI z `_`.
9. Podczas debugowania na żywo pytaj zwykłym tekstem (nie narzędziem wielokrotnego wyboru).
10. Commit / push – **tylko na prośbę użytkownika**. Przed commitem **zaktualizuj ten plik** (ten sam commit); zrobione → krótko do ZROBIONE (tylko fakty potrzebne dalej).
11. **„Zaczynamy krok X” = pokaż diff kroku X w czacie i czekaj.** Odpowiedzi na pytania projektowe nie są zgodą na pisanie kodu.
12. **Wzorce z TEGO SAMEGO kontrolera:** na STM32 jak w kodzie STM32, na ESP32 jak w ESP32.
13. **Pamięć dynamiczna:** w każdym kroku wskaż właściciela `pData` i gdzie jest zwalniane – po użyciu ORAZ na każdej ścieżce błędu; pilnuj podwójnego zwolnienia (mapa w sekcji BIEŻĄCE).
14. **Nazwy blokad:** uchwyt/metoda mutexu ma „Mutex” w nazwie, nie „Semaphore”.
15. **`new`:** zawsze `new (std::nothrow)` + `assert`/`configASSERT` (albo `if` + obsługa) zaraz po nim – wyjątki C++ wyłączone w obu projektach. `pData` zawsze jako `char[]` (zwalnia `QueueDeleteDataFromPointer()` – `delete[] (char*)`).
16. **Każda nowa struktura ramki `i2cFrame_*`** – `static_assert(sizeof(...) <= I2C_FRAME_MAX_LEN)` zaraz pod definicją.

---

## 1. Środowisko i testy

| | |
|---|---|
| ESP32 | `02_Firmware/01_ESP32/HMI_and_bluetooth` – ESP-IDF `release-v5.2` (`C:/esp/release-v5.2/esp-idf`, narzędzia `C:\Espressif`), Espressif-IDE, biblioteka **ESP32-A2DP** (pschatzmann) + arduino-audio-tools |
| STM32 | `02_Firmware/02_STM32/Radio_main` – STM32H7A3RITx, STM32CubeIDE 2.0.0 (projekt CubeMX 6.11.1, FW_H7 V1.11.2 – przy pytaniu o migrację wybierać „Continue”), HAL, FreeRTOS 10.3.1, RNG (HSI48) |
| Pliki wspólne | `HMI_and_bluetooth/main/common/` (`comunicationProtocol.h`, `comunicationStructures.h`, `i2c_slave_master_queueClass`, checksum) – kompilowane w obu projektach (STM32 – pliki podlinkowane w `.project`). Uwaga: plik otwarty w IDE ze starą treścią potrafi nadpisać zmiany – zamknąć przed edycją |
| Debug ESP32 | J-Link CE + OpenOCD; gdb 12.1 wpisany ręcznie (`${GDB_CLIENT_EXECUTABLE}` = gdb 16.3 → „Process not Terminated”); ESP-IDF Serial Monitor wymaga wybranego projektu, baud z `sdkconfig` (115200) |
| Build z terminala | STM32: `make -j8 all` w `Radio_main/Debug` (toolchain + make z pluginów `C:\ST\STM32CubeIDE_2.0.0`; nowy plik .c/.cpp trafia do makefile dopiero po Refresh + Build w CubeIDE). ESP32: `ninja` w `HMI_and_bluetooth/build` z `PATH` (ccache, xtensa `esp-13.2.0_20250707`, cmake 3.30.2, ninja 1.12.1 z `C:\Espressif\tools`, python venv `release-v5.2`) oraz `IDF_PATH=C:/esp/release-v5.2/esp-idf`, `IDF_PYTHON_ENV_PATH` (`export.ps1` nie działa z terminala) |
| Testy sprzętowe (Claude) | COM10 = ESP32 (CP210x, 115200, reset linią RTS), COM5 = STM32 (ST-Link VCP, 115200). **Oba IDE ZAMKNIĘTE** (inaczej J-Link: `Unexpected idcode after end of chain … double-check your JTAG setup`). STM32: `STM32_Programmer_CLI -c port=SWD mode=HOTPLUG` (`-w elf -v`, `-rst`) – **`-halt` NIE trzyma rdzenia** (rusza po rozłączeniu CLI); trwały halt = OpenOCD w tle: `openocd -f interface/stlink.cfg -f target/stm32h7x.cfg -c "gdb_port disabled" -c "telnet_port disabled" -c "tcl_port disabled" -c init -c halt`, potem zamknąć proces i `-rst`. ESP32: wgrywanie przez **J-Link + OpenOCD** z katalogu `build` (`program_esp_bins . flasher_args.json verify reset exit`, `adapter speed 2000`) – esptool przez COM10 bez auto-download. **Przed wgraniem ESP32 – trwały halt STM32** (programowanie sieje na I2C/INT). **NIGDY nie wgrywać przy otwartym IDE** – przerwane wgrywanie (2026-12-06) zostawiło pustą aplikację → pętla restartów (`Factory app partition is not bootable`), a JTAG nie dał rady jej zapisać (`cpu1 Examination failed`, `Failed to transfer flash data block`). **Odzyskanie (działa):** użytkownik trzyma BOOT, naciska EN, puszcza BOOT → `python -m esptool --chip esp32 -p COM10 -b 460800 --before no_reset --after hard_reset write_flash --erase-all @flash_args` w `build` (`--erase-all` kasuje też NVS – parowanie BT). **pyserial: przed `open()` ustawić `rts=False`, `dtr=False`** – domyślne otwarcie COM10 trzyma ESP32 w resecie (wygląda jak martwy / ciągle restartujący się ESP32). Skrypty testów: scratchpad sesji (`link_test*.py`, pyserial z venv ESP-IDF) |
| Słownik pisowni (Eclipse) | `C:\Users\dbank\eclipse_slownik_pl.txt` (słowa z komentarzy, bez literówek) – Preferences → Spelling → User defined dictionary, kodowanie UTF-8 |

---

## 4. Bluetooth – OSOBNY PLIK `KONTEKST_BLUETOOTH.md`
- Sterowanie BT ze STM32 (komendy, zasada „BT gra tylko na polecenie STM32”, kroki B1–B4, zasady pisania funkcji BT, testy), dioda statusu BT (dawny PRIORYTET 1), usunięcie BTstack, fakty o zrobionym BT.
- Wątek BT – osobna gałąź z `main` PO scaleniu `poprawa-i2c`; na `poprawa-i2c` BT nie robimy.

### Drobne (zgłoszone, czekają na decyzję)
- ESP32: destruktor `i2cEngin_slave` nie usuwa kolejek (obiekt `static`, bez skutku).
- ESP32 `NVSeeprom.cpp` ~570: nieaktualny numer linii w komentarzu.
- `bt_audio.cpp`: wcięcie w `btAudioNext()`; literówki w nazwach (`Transision`, `Intrrrupt`, `EXECUTALBE_…`, `ereaseAndInit`, `EQUIALISER`, `INTERRUP_REQUEST`, `highZenablet`) – tylko jeśli użytkownik zechce.
- Pliki `bt_audio — kopia.cpp/.h` – do decyzji użytkownika (niekompilowane).
- **STM32 – `malloc`/`free` newlib prawdopodobnie NIE thread-safe** (`configUSE_NEWLIB_REENTRANT 1`, brak `__malloc_lock`/`__malloc_unlock`); `new`/`delete` `pData` w kilku taskach → ryzyko rzadkiego uszkodzenia sterty. `new` idzie na stertę newlib, nie FreeRTOS.
- **STM32 – parser może stać do 700 ms:** `keyboardToRadioMeny()` ignoruje wynik `queueRadioMenuKbrdSend()` (czeka do 700 ms).
- STM32 `device_StepperOptoPowerOFF.cpp` ~59-74: luźne deklaracje funkcji i powtórzone `#define MOTOR_SUBCOMMAND_*`.
- ESP32 `keyboard.cpp`: `vTaskSuspend()` z ISR (`#warning`, bug z dawnej analizy) – otwarte.
- **SPRZĘT (następna wersja płytki):** BUT_1 = GPIO36, BUT_2 = GPIO39 – errata ESP32 (szpilki przy BT); programowo odfiltrowane; docelowo inne GPIO albo filtr RC (np. 10 kΩ / 10 nF). Linia resetu ESP32 ze STM32 – użytkownik dorobi (power off STM32 = PA0, już na schemacie).
- ESP32 po `--erase-all` (2026-12-06): `BT_AV: NVS OPEN ERROR` przy starcie BT – NVS wyczyszczone, parowanie BT od nowa; obserwować (wątek BT).

---

## 5. DO ZROBIENIA – I2C / ogólne
- `ESP_I2C_BUS_DELAY` 7 ms – próba zmniejszenia osobnym krokiem, z testem szybkich serii ramek LED.
- Opcja (niezaakceptowana): mutex szyny I2C → mutex rekurencyjny.
- si4689: obrazy ~520 kB, I2C1 ~100 kHz → ~48 s ładowania; `HOST_LOAD` porcjami, oddawać mutex szyny po porcji; rozważyć 400 kHz lub SPI flash.
- ESP32 (znane): okno między callbackiem a ponownym `i2c_slave_receive()` dla RX (stąd `ESP_I2C_BUS_DELAY`).
- **Migracja ESP32 na ESP-IDF 6.2 – PO zakończeniu pełnej obsługi błędów I2C** (decyzja użytkownika 2026-12-06; usuwa błąd sterownika I2C slave 5.2 i obejście: ramka max 32 B).
  **Warunek (użytkownik musi to przemyśleć):** NIE zaczynać samodzielnie. Gdy dojdziemy do tego etapu – **jasno i osobno zapowiedzieć migrację** i przedstawić: co się zmienia (sterownik I2C slave, API, biblioteka ESP32-A2DP / arduino-audio-tools, narzędzia, Espressif-IDE), ryzyka, co trzeba przetestować, plan kroków i możliwość powrotu – i czekać na wyraźną decyzję użytkownika.
- Decyzje użytkownika: printfy DIAG ESP32 zostają; IWDG – nic nie robimy; `adapter speed` 12000 (przy problemach 2000).
- **Ostatni krok projektu:** usunąć pliki `KONTEKST_*.md` z repozytorium.

---
---

## ZROBIONE – fakty potrzebne dalej (szczegóły: historia gita)

### Łącze STM32 ↔ ESP32 – R1 / R2: kod łącza w osobnych klasach (2026-12-06, PRZETESTOWANE)
- **Opis mechanizmu** przeniesiony z `comunicationProtocol.h` do wspólnego `common/comunicationProtocol/comunicationLink.h` (nowy pkt 0 „podział kodu”, `#define I2C_LINK_UP_BIT` wspólny dla obu stron); w `comunicationProtocol.h` zostały tylko ramki i `SYSTEM_I2C_*` + odnośnik. STM32 `.project`: link `Core/Inc/SileliS_code/comunication_Link.h`.
- **STM32 `esp32Link`** (`comunication_esp32Link.h/.cpp`): `i2cLinkControl`, `supervise()`, `isUp()`, `setDown()`, `SystemFrameParser()`, prywatne `generateBootId()`, `sendSystemFrame()`, `handleSyncAck()`, `handleKeepaliveAck()`; TAG `ESP32 link log:`. Konstruktor `(pi2cMaster->getTransmitQueue(), pESP32)`. Transport (`esp32_i2cComunicationDriver`): `attachLink()`, `discardPendingInterruptRequests()` (xQueueReset semafora INT – woła `setDown`), wskaźnik `pLink`; bramki `pLink->isUp()`, błędy `pLink->setDown()`, ramki SYSTEM `pLink->SystemFrameParser()`. `tasksFunctions.cpp`: `pESP32Link` (static obiekt po driverze, `attachLink` przed taskami), task `i2cLink` → `pESP32Link->supervise()`.
- **ESP32 `stm32Link`** (`i2c_engine/i2c_link_stm32.h/.cpp`, dopisany do `main/CMakeLists.txt`): `i2cLinkControl`, `SystemFrameParser()` (przeniesiony z `tasksFunctions.cpp`), `isUp()`, `waitForUp()`, `reportDroppedFrame()`, `reportTxSuccess()`, `reportTxError()` (zwraca liczbę błędów z rzędu), statyczne `isKeepaliveFrame()`; prywatne `handleSync()`, `handleKeepalive()`, `printDroppedSummary()`, `sendSystemFrame()`; `I2C_LINK_DROPPED_LOG_PERIOD_MS`; TAG `STM32 link log:`. Transport (`i2cEngin_slave`): `attachLink()`, `pLink`, `txQuietFrame` (zostaje – tylko logi). `tasksFunctions.cpp`: `p_stm32Link` (static po `i2cSlaveObject`, `attachLink` przed taskami); `app_main.cpp`: `p_stm32Link->waitForUp()`.
- STM32 build z terminala: nowy `.cpp` dopisany ręcznie do `Debug/Core/Src/SileliS_code/subdir.mk` i `Debug/objects.list` (nie w repo; CubeIDE i tak przegeneruje po Refresh).
- Test 2026-12-06: R1 (nowy STM32 + stary ESP32) i R2 (oba nowe): reset ESP32 → DOWN → UP → ReturnInit ✅; ESP32 6 s w resecie → SYNC co 1 s, NACK bez `assert`, powrót ✅; reset STM32 → ESP32 bez restartu, `STM32 restarted`, UP ✅; 20 s pracy – cisza w logach ✅. Uwaga: po wgraniu ESP32 przez J-Link (`program_esp_bins … reset`) ESP32 nie wystartował sam – ruszył dopiero po resecie RTS (COM10).

### Łącze STM32 ↔ ESP32 – S3: keep-alive i nadzór łącza na STM32, re-init po UP (2026-12-06, PRZETESTOWANE)
- Wspólne: `SYSTEM_I2C_KEEPALIVE 0x03` / `_KEEPALIVE_ACK 0x04`; pełny opis mechanizmu (role, ramki, boot ID, maszyny stanów, scenariusze, czasy, logi) – blok „ŁĄCZE STM32 <-> ESP32 - SYNCHRONIZACJA (SYNC) I KEEP-ALIVE” w `comunicationProtocol.h`. `HMI_INPUT_VIRTUAL 'N'` – kod klawiatury wirtualnej („null keyboard”).
- STM32 (`comunication_esp32i2cComunicationDriver`): `i2cLinkControl` + `linkEvents` (`I2C_LINK_UP_BIT`), `keepaliveMisses`; `linkSupervise()` (co `I2C_LINK_SYNC_PERIOD_MS` = 1 s: DOWN → `SYNC`; UP → `KEEPALIVE`, po `I2C_LINK_KEEPALIVE_MISSES_TO_DOWN` = 5 brakach DOWN), `linkSetDown(reason)` (kasuje bit, `xQueueReset` semafora INT, log tylko przy przejściu), `linkSendSystemFrame()`, `linkHandleSyncAck()` (DOWN → UP + `parserFunction::esp32LinkUpToRadioMenu()`), `linkHandleKeepaliveAck()` (inny boot ID → `esp32 restarted` + DOWN). Bramki: `masterTransmitData` (DOWN → `HAL_ERROR`, `pData` zwalnia task TX), `parseReceivedData` (DOWN → tylko `SYSTEM`). NACK / błąd odczytu / zła długość / zły stan → log, zwolnienie bufora, `idle`, `linkSetDown` (bez `assert`); `esp32I2cIntrrruptRequest` `default` – tylko log.
- Task `i2cLinkSupervisor` tworzony NA KOŃCU `initTaskFunctions()`.
- **Re-init po UP:** wirtualny klawisz `ESP32_LINK_RESTORED` (`{HMI_INPUT_VIRTUAL, 0x01}`) do kolejki menu → `radioMenu::menuFunction_esp32LinkRestored()` → `curretDevice->execCurrentReturnInit(this)` (stan menu tylko w tasku menu, bez mutexu). Tablica klawiszy: `EXECUTALBE_BUTTONS_ARRAY_SIZE` 26 (fizyczne) + `EXECUTALBE_BUTTONS_VIRTUAL_KEYBOARD_ARRAY_SIZE` 1 = `EXECUTALBE_BUTTONS_ALL_ARRAY_SIZE`; wirtualne sloty za fizycznymi, bindowane RAZ (blok `radioMenuButtonsAssignedInMainMenu == false`), jak klawisze głównego menu.
- ESP32: `linkHandleKeepalive()` → `KEEPALIVE_ACK` z echo; ramki keep-alive bez logów DIAG (`isKeepaliveFrame()`, `txQuietFrame`).
- Test 2026-12-06: 25 s pracy – cisza w logach, 0 restartów ✅; reset ESP32 (RTS) → NACK → DOWN → SYNC → `esp32 restarted` → UP → ReturnInit (USB / Bluetooth) ✅; ESP32 6 s w resecie → `SYNC` co 1 s z NACK, bez `assert`, powrót ✅; reset STM32 → ESP32 dostaje `SYNC` z nowym boot ID, bez restartu ✅; reset ESP32 w menu peryferiów → `Left<->Right ReturnInit`, diody i wskazówka wracają (potwierdził użytkownik) ✅.

### Menu STM32 – M1: `ReturnInit` dla peryferiów (2026-12-06, PRZETESTOWANE razem z S3)
- 11 peryferiów (`menu_radioMenu_periphery_*`: antena, backlight, bass, frontRear, leftRight, lhBoost, middle, subwoofer, treble, tipCalibrationLeft/Right): `..._Init` = log + inicjalizacja urządzenia + wywołanie `..._ReturnInit(context)`; `..._ReturnInit` = bindowanie klawiatury, stepper, LED (przeniesione z `Init`); `menu_radioMenu.cpp` binduje `ReturnInit` zamiast `nullptr`. Wzór jak w urządzeniach audio.

### Łącze STM32 ↔ ESP32 – S2: stan łącza na ESP32, BT czeka na łącze, bramka, timeout bez `assert` (2026-12-06, PRZETESTOWANE)
- `i2cLinkControl` (ESP32) + `linkEvents` (grupa zdarzeń, `I2C_LINK_UP_BIT`), `txErrorsInRow`, `droppedFrames` / `droppedLastGroup` / `droppedLogTick`; `linkIsUp()`, `linkWaitForUp()`, `linkPrintDroppedSummary()`. Łącze startuje DOWN, pierwszy `SYNC` → UP (przy UP: podsumowanie odrzuconych, zerowanie `txErrorsInRow` i `droppedLastGroup`).
- Bramka w `i2cSendDataToTransisionQueue()`: w DOWN ramki inne niż `SYSTEM` odrzucane (`delete[] pData`, `pdFALSE`; wywołujący nie zwalnia), log – podsumowanie co `I2C_LINK_DROPPED_LOG_PERIOD_MS` (1 s).
- `app_main.cpp`: `p_i2cSlave->linkWaitForUp()` przed `bt_audio_sink testBT(...)` (+ `#include "i2c_engine/i2c_engine_slave.h"`) – **koniec panicu startu z BT**; `vTaskDelay(100)` jeszcze zostaje (S5).
- `bt_audio.cpp` `sendToMaster*()`: `assert(frameQueued == pdTRUE)` → log `BT audio: … state frame not sent`.
- `i2cSlaveTransmit` timeout / błąd: log `… - frame dropped, TX FIFO flushed (n in a row)` + `DIAG TX FAIL`, `i2c_ll_txfifo_rst(&I2C0)`, zwolnienie `pData`, powrót do `idle` (dawniej `assert(0)`); `txErrorsInRow` zerowany po udanej wysyłce.
- Test: 3× start obu z BT (BT rusza po `link UP`, STM32 dostaje ramki BT) ✅; reset STM32 ✅; STM32 zatrzymany 6 s w trakcie startu BT → 4× `TIMEOUT … frame dropped, TX FIFO flushed`, bez panicu, po wznowieniu wysyłka działa ✅; reset samego ESP32 → czeka w DOWN (S3).


### Łącze STM32 ↔ ESP32 – S1: `SYNC` / `SYNC_ACK` z boot ID (2026-12-05, `235d0220`, PRZETESTOWANE)
- Wspólne: `systemStruct` / `i2cFrame_system` (10 B) + `static_assert`, `SYSTEM_I2C_*`, opis protokołu w `comunicationProtocol.h`.
- STM32: `i2cLinkControl` (`ownBootId`, `peerBootId`) w `esp32_i2cComunicationDriver`; `linkGenerateBootId()` (RNG, przy błędzie SysTick + log), `linkSupervise()`, `linkSendSync()`, `SystemFrameParser()`, `linkHandleSyncAck()` (tylko `echoBootId == ownBootId`); task `i2cLink` (`i2cLinkSupervisor`, prio +1, co 1 s) – dziś `SYNC` tylko do pierwszego `SYNC_ACK`.
- ESP32: `i2cLinkControl` w `i2cEngin_slave` (`esp_random()`), `linkHandleSync()` (log, wykrycie restartu STM32, `SYNC_ACK`), `linkSendSystemFrame()` (też dla `KEEPALIVE_ACK`); `SystemFrameParser()` w `tasksFunctions.cpp`.
- Test: start obu ✅, reset STM32 (ESP32 wykrywa restart) ✅, ESP32 6 s po STM32 (STM32 czeka w pętli pingu) ✅, reset ESP32 (RTS) – bez panicu, STM32 nie wie (S3).

### I2C – jedna ramka ESP32 → STM32 o stałej długości 32 B (2026-12-05, GOLDEN SAMPLE na `main`, PRZETESTOWANE)
- Nagłówek `i2cFrame_commonHeader`: `crcSum`, `commandGroup`, `dataSize` (`uint8_t`, długość CAŁEJ ramki) – 3 B. Ramki: klawiatura 5 B, BT 5 B, silnik 12 B, LED 21 B, SYSTEM 10 B.
- `I2C_FRAME_LEN_ESP32_TO_STM32` = 32 (STM32 zawsze czyta całe FIFO; ESP32 wykrywa odczyt po `tx_fifo_cnt == 0`, rejestr 6-bit); `I2C_FRAME_MAX_LEN` = 31 – limit każdej struktury (zapis 32 B przekręca 5-bitowy `rx_fifo_end_addr` i ESP32 gubi ramkę). Obie z `ESP32_SLAVE_RECEIVE_BUFFER_LEN` (= FIFO 32, obejście błędu sterownika IDF 5.2).
- Kontrola długości w kodzie `[sizeof(nagłówek) .. I2C_FRAME_MAX_LEN]`: ESP32 `i2cSendDataToTransisionQueue` / `i2cSlaveReceive`, STM32 `masterTransmitData` / `masterReceiveData`.
- ESP32 `i2cSlaveTransmit`: `txFrame[32]` (ramka + zera), jeden `i2c_slave_transmit`, jeden impuls INT; ring buffer 64 B = 2 × 32 → ramka nigdy nie dzielona. Stany: `idle`, `packageDataInTransmition`, `packageDataTransmited`, `errorInTransmition`, `timeoutInTransmition`.
- STM32 `masterReceiveData`: jeden odczyt 32 B do `char[32]`, długość z nagłówka; przy błędzie bufor zwalniany na miejscu.

### ESP32 – fałszywe przerwania przycisków GPIO36/39 przy BT (2026-12-05, PRZETESTOWANE)
- `button_isr_handler` (`keyboard.cpp`): na wejściu `buttonsGetLevel() == BUTTONS_ALL_RELEASED` (`keyboard.h`, `0b01111111`) → szpilka, wyjście bez timera debounce (bez tego: blokada przerwań enkoderów i ramki `{'b', 0}` do STM32).

### Mutexy (2026-11-25) – zasady, które MUSZĄ zostać
- Blokada zasobu = mutex (startuje wolny, Give tylko przez właściciela, nie w ISR); sygnalizacja = semafor. STM32: `handle_i2cBusMutex` (`i2cMasterMutexTake/Give()`), `peripheryMenu_TimeoutCounterMutex`, `peripheryMenu_TaskSuspendAllowedMutex`; ESP32: `handlerMutex_ledDisplay_Backlight` (`MutexTake/Give()`), `xI2CMasterMutex`.
- **Bez zakleszczenia:** (a) task timeoutu menu bierze `peripheryMenu_TaskSuspendAllowedMutex` tylko na chwilę i ZAWSZE oddaje przed czymkolwiek innym; (b) task menu zawiesza task timeoutu TYLKO trzymając ten mutex. Kolejność blokad: TaskSuspend → licznik. Oba taski LED ESP32 zawieszają się dopiero PO `MutexGive()`.

### Start STM32 i obiekty (2026-11-23/25)
- Obiekty urządzeń: `static` lokalny w funkcji + globalny wskaźnik `pX = &obiekt` (task `startUpTask_initTaskFunctions` usuwa się sam); NIE obiekty globalne.
- Parser może dostać ramkę klawiatury przed utworzeniem `pRadioMenu` – `keyboardToRadioMeny()` odrzuca ją z logiem (bez `assert`). EXTI ma guard `esp32I2cInitialised && pESP32 != nullptr`.

### Bluetooth
- `bt_audio_sink` (ESP32) i odbiór stanu BT na STM32 – `KONTEKST_BLUETOOTH.md`, „ZROBIONE – BT”.
