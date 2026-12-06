# KONTEKST: Mustang Radio – ESP32 (HMI + Bluetooth) ↔ STM32 (radio, menu)

> **Dla Claude:** przeczytaj cały plik, zanim cokolwiek zrobisz. Co jest do zrobienia, zasady pracy, na końcu fakty z rzeczy zrobionych, potrzebne dalej (sekcja **ZROBIONE**).
> Numery linii są orientacyjne – przed każdą zmianą przeczytaj aktualny plik.
> Stan na: **2026-12-06** – gałąź `poprawa-i2c`; synchronizacja łącza STM32 ↔ ESP32: **S1 i S2 zrobione i przetestowane, następny S3 (STM32)**.
> **CZYM SIĘ TERAZ ZAJMUJEMY (2026-12-06):** synchronizacja łącza STM32 ↔ ESP32 (sekcja BIEŻĄCE). S1 i S2 zrobione, przetestowane na sprzęcie i w commicie. **Następny krok: S3 (STM32)** – `linkSupervise()` z DOWN/UP (`SYNC` co 1 s w DOWN), grupa zdarzeń, bramka w wysyłce/odbiorze, menu czeka na łącze, NACK / błędy odczytu / zły stan odbioru bez `assert`, nowy boot ID ESP32 → init + post-init aktywnego urządzenia. Zacząć od pokazania diffu S3.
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
- **Stan łącza = struktura `i2cLinkControl` w obiekcie I2C** (STM32 `esp32_i2cComunicationDriver`, ESP32 `i2cEngin_slave`): stan DOWN/UP, własny boot ID, boot ID drugiej strony, licznik braków, czas ostatniego keep-alive + **grupa zdarzeń FreeRTOS z bitem `I2C_LINK_UP`**.
  STM32: task `i2cLink` tylko woła `pESP32->linkSupervise()`. ESP32: timer/mały task co okres (wiek `KEEPALIVE`, karuzela w DOWN); `*_ACK` wysyła parser ESP32 (`linkSendSystemFrame()`).
- **Wstrzymanie tasków do UP – w samych taskach, przed `while`:** `xEventGroupWaitBits(..., I2C_LINK_UP, ..., portMAX_DELAY)`. ESP32: start BT (`bt_audio_sink` + `btAudioDeviceOn()` w `app_main`) czeka na bit → przy starcie nie leci żadna ramka BT. STM32: task menu (`manageRadioButtonsAndMenu`) czeka na bit. NIE czekają: klawiatura ESP32 (POWER w DOWN), taski I2C.
- **Bramka w JEDNYM miejscu wysyłki/odbioru po każdej stronie:** w DOWN tylko ramki `SYSTEM`. ESP32 `i2cSendDataToTransisionQueue()` – inne odrzucane (`delete[] pData`, `pdFALSE`); STM32 task wysyłki – inne odrzucane (`pData` zwalnia task jak dziś), odbiór przyjmuje tylko `SYSTEM`. Konstruktory wysyłające LED przy starcie bez zmian – ramki odpadną na bramce.
  ESP32 w DOWN: klawiatura odrzucana od razu; BT = informacja o STANIE → nic do kolejki, po UP jedna migawka (`sendToMaster*()`). Uwaga: `bt_audio.cpp` `sendToMaster*()` (~49/58/67/76) mają `assert(frameQueued == pdTRUE)` → przy bramce / pełnej kolejce panic – w S2 nie wysyłać w DOWN (stan jest w strukturze), a `assert` → log i pominięcie (`pData` zwalnia `QueueSend`).
- **Po (ponownym) UP** z nowym boot ID ESP32 (restart / reset / programowanie ESP32): STM32 **koniecznie wykonuje init i post-init aktywnego urządzenia** (`deviceInit()` itd.) – diody, silnik itd. się zgadzają. Nowy boot ID STM32 → ESP32 wysyła migawkę stanu BT.
- **Zerwanie łącza w trakcie transmisji – minimalna obsługa błędów już w krokach S:** błąd transportu (STM32: NACK, szyna zajęta, timeout DMA; ESP32: timeout wysyłki) → log, odrzucenie ramki (`pData` wg mapy niżej), zgłoszenie do nadzoru łącza; kolejne błędy → DOWN → `SYNC` → re-init. ESP32 dodatkowo: reset TX FIFO + `idle` (bez tego wysyłka stoi na zawsze; przy ramkach 32 B ring buffer jest wtedy pusty – wystarczy reset sprzętowego FIFO, potwierdzić na sprzęcie). STM32 przy DOWN: zerować stan odbioru i semafor zliczający INT.
- **Akcja STM32 przy DOWN (po 5 brakach):** ta sama funkcja co `POWER_ON_OFF_LONG_RELEASED` + GPIO wyłączające (GPIO – użytkownik poda); w tym miejscu `//todo: reset ESP32 linią GPIO (HW do dorobienia) – N prób; jeśli nie pomoże – power off`.
  UWAGA: dziś STM32 nie ma własnej linii power off (`main.h`: UART, INT PB5, I2C1) – power off idzie ramką `MOTOR_SUBCOMMAND_POWER_OFF` przez ESP32 (MCP23008) → zadziała tylko, gdy ESP32 przyjmuje zapisy.
- **ESP32 w DOWN:** karuzela kolorów na 3. diodzie (`errorLed`, R → G → B → biały …; „fałszywe” ramki `i2cFrame_hmiLeds` do kolejki LED – `pLedDisplay->QueueSendDataToLedTask`, jak parser przy `I2C_COMMAND_GROUP_LEDS`); **`POWER_ON_OFF_LONG_RELEASED` (`0xfe`) → ESP32 sam robi power off** (GPIO – użytkownik poda, na razie `pMotor->radioPowerOff()`; podobnie dziś awaryjny reset przy `Queue feeding error`, `tasksFunctions.cpp` ~186-195).
- **Kroki (każdy z testem na sprzęcie):**
  - **S1 – ZROBIONE i PRZETESTOWANE** (ZROBIONE).
  - **S2 – ZROBIONE i PRZETESTOWANE 2026-12-06** (ZROBIONE). Ograniczenie do S3: restart samego ESP32 przy działającym STM32 → ESP32 czeka w DOWN (STM32 nie ponawia `SYNC`).
  - **S3 – NASTĘPNY** – STM32: `linkSupervise()` z DOWN/UP (`SYNC` co 1 s w DOWN), grupa zdarzeń, bramka w wysyłce/odbiorze, menu czeka na `I2C_LINK_UP`; NACK / błędy odczytu / zły stan odbioru → log, odrzucenie, reset stanu, zgłoszenie do nadzoru; nowy boot ID ESP32 → init + post-init aktywnego urządzenia. Test: programowanie / reset ESP32 przy działającym STM32 – bez assertu, wszystko wraca samo.
    (Dziś przy restarcie ESP32 z zakłóceniami na INT: STM32 `assert` NACK w `masterReceiveFromESP32_DMA` + `esp32I2cIntrrruptRequest` stan 3.)
  - **S4** – keep-alive co 3 s, DOWN po 5 brakach; STM32: akcja przy DOWN (power off, `//todo` reset); ESP32: karuzela + POWER long release → power off; nowy boot ID STM32 → migawka BT. Test: reset i zatrzymanie każdej ze stron w trakcie pracy.
  - **S5** – usunięcie obejść czasowych (`vTaskDelay(100)` w `app_main.cpp`, ewent. `esp32I2cInitialised` / `ESP32_READY_SETTLE_MS` / pętla pingu) – za zgodą użytkownika.
  - Potem: pełna obsługa błędów (niżej).
- **Do ustalenia przy S4:** czy na ESP32 w DOWN POWER działa na długie (`0xfe`, ustalone) – potwierdzić przy diffie.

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
5. Kroki: szkielet handlera bez zmiany zachowania (FATAL = log + `assert`) po obu stronach → zamiana `assert(0)`/`//todo`; walidacja `header.dataSize == sizeof` ramki grupy (DROP_FRAME) po obu stronach; ESP32: liczba odebranych bajtów z `rx_fifo_end_addr` zamiast długości z nagłówka (w `rx_data.data` mogą być stare bajty);
   STM32 szyna: NACK → ponowienie N razy; BUSY/STALL → `I2C_Master_Abort()` + odzyskanie szyny (9 impulsów SCL + STOP na PB8/PB9 jako GPIO) + `HAL_I2C_DeInit/Init`; `I2C_MASTER_STALL_ASSERT_MS` 10 s (trzyma mutex szyny) → kilkadziesiąt ms; wynik `setI2cAdressToAdressQueue()` (dziś ignorowany) → handler.
6. Miejsca `assert` do objęcia: STM32 `comunication_i2cEngine.cpp` (BUSY/START/STALL, `ping()`), sterownik ESP32 (TX/RX), nieznany adres w taskach (`tasksFunctions.cpp`); ESP32 parser, ISR (pełna kolejka), `i2c_engine_master.cpp` (MCP23008).
7. **Pytanie otwarte:** błędy programu (brak pamięci, za długa ramka, nieznany adres w kodzie) też przez handler z akcją FATAL (log + `assert`)? (rekomendacja: tak).
- Później: zapis STM32 → ESP32 może przepaść bez śladu (okno nieuzbrojonego odbioru ESP32, STM32 dostał ACK) – potwierdzenia / odświeżanie stanu; `case` si468x / TDA741x / 24C16.

---

## PRIORYTET 1 (odłożony na po synchronizacji) – STM32: dioda statusu (`errorLed`) dla BT

Marker: `//#error Tutaj dać świecenie LED trzeciego` (zakomentowany przez użytkownika) w `device_btAudio.cpp` ~94 (`case BT_SUBCOMMAND_STATE_CONNECTION`). Trzecia dioda (`ledsController::errorLed`) = **dioda statusu**: BT → stan połączenia; AM/FM/DAB → „Active antena”; SD/USB → „Media In” (komentarze w `radioMenuAudio*_ReturnInit`).
**Zasada:** dioda statusu pokazuje stan TYLKO aktualnie granego źródła. Ramka stanu od nieaktywnego źródła zapisuje się do struktury, diody NIE zmienia. Przy przełączeniu źródła dioda ustawiana od nowa (`ReturnInit`/`Init`).
Uwaga: w stanie DOWN łącza 3. dioda = karuzela ESP32 (sekcja BIEŻĄCE).
**Kolejność obiektów w `initTaskFunctions()` (`tasksFunctions.cpp`):** `pi2cMaster` (w `startUpTask_initTaskFunctions`) → `pESP32` → `pHmiLeds` → `pStepperMotor` → `pBtAudio` → taski I2C (odbiór, nadawanie, `esp32IntReq`, parser, `i2cLink`) → `pRadioMenu` + jego taski. Najpierw WSZYSTKIE obiekty urządzeń ESP32, potem taski; przyszłe AM/FM/DAB/SD/USB – za BT. Konstruktory `ledsController`, `StepperOptoPowerOFF`, `btAudioDevice` są pasywne.
**Kroki (każdy osobno: diff → akceptacja):**
2. **NASTĘPNY:** mutex w `ledsController` – ustawienie diody + wysyłka chronione razem (menu i parser). Nazwy z „Mutex”. API: A – publiczne take/give z timeoutem (rekomendacja), B – metody z mutexem w środku.
3. Timeout wysyłki diod jako parametr (domyślnie dzisiejszy), parser woła z 0.
4. Konstruktor `btAudioDevice(btAudioState*, ledsController*)` + `assert` + wywołanie w `tasksFunctions.cpp`.
5. Flaga „BT aktywnym źródłem” w `btAudioDevice`: true w `radioMenuAudioBluetooth_Init`, false w `_DestroyInit` (do ustalenia: własna flaga czy bieżący węzeł audio w `radioMenu`).
6. `device_btAudio.cpp` ~94: gdy BT aktywny – dioda wg stanu połączenia, wysyłka z timeoutem 0, błąd → log; usunąć marker `//#error`.
7. `radioMenuAudioBluetooth_ReturnInit`: dioda wg `isConnectionState()`.
8. Później ten sam wzorzec: Active antena (AM/FM/DAB), Media In (SD/USB).
- `errorLed` → `statusLed`: pominąć albo na końcu, osobny krok. Kolory (potwierdzić przy kroku 6): CONNECTED – niebieski ciągły; CONNECTING / DISCONNECTING – miga niebieski/czarny; DISCONNECTED – zgaszona.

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
| Testy sprzętowe (Claude) | COM10 = ESP32 (CP210x, 115200, reset linią RTS), COM5 = STM32 (ST-Link VCP, 115200). **Oba IDE ZAMKNIĘTE** (inaczej J-Link: `Unexpected idcode after end of chain … double-check your JTAG setup`). STM32: `STM32_Programmer_CLI -c port=SWD mode=HOTPLUG` (`-w elf -v`, `-rst`) – **`-halt` NIE trzyma rdzenia** (rusza po rozłączeniu CLI); trwały halt = OpenOCD w tle: `openocd -f interface/stlink.cfg -f target/stm32h7x.cfg -c "gdb_port disabled" -c "telnet_port disabled" -c "tcl_port disabled" -c init -c halt`, potem zamknąć proces i `-rst`. ESP32: wgrywanie przez **J-Link + OpenOCD** z katalogu `build` (`program_esp_bins . flasher_args.json verify reset exit`, `adapter speed 2000`) – esptool przez COM10 NIE działa (brak auto-download). **Przed wgraniem ESP32 – trwały halt STM32** (programowanie sieje na I2C/INT). Skrypty testów: scratchpad sesji (`link_test*.py`, pyserial z venv ESP-IDF) |
| Słownik pisowni (Eclipse) | `C:\Users\dbank\eclipse_slownik_pl.txt` (słowa z komentarzy, bez literówek) – Preferences → Spelling → User defined dictionary, kodowanie UTF-8 |

---

## 4. DO ZROBIENIA – Bluetooth

### 4.1 TEST NA SPRZĘCIE (do zrobienia przy okazji)
- Start radia: printf, ping ESP32, LED, stepper, klawiatura/enkodery, menu, NVS na ESP32.
- Klawisz/enkoder w trakcie startu STM32: log `keyboard frame dropped - radioMenu not created yet`, bez crasha.
- Mutexy: EQ → powrót po ~12 s do tego samego urządzenia; długie EQ (powrót od razu); krótkie VOL w EQ (następne urządzenie); kilka cykli; ESP32: podświetlenie, mignięcie przy klawiszu, diody po ramkach LED.
- BT odbiór na STM32: log `BT audio device log: ...` przy On, połączeniu telefonu, play/pause, rozłączeniu.
- BT na ESP32: On → telefon łączy się → Off (telefon traci radio z listy, STM32 dostaje DISCONNECTED/STOPPED/piny/OFF); On ponownie (auto-reconnect); podwójne On / Off; kolejność high-Z → OFF.
- Przy każdym teście: brak `TIMEOUT_IN_TRANSMITION` i `RX/TX frame length out of range` w logach.

### 4.2 ESP32 – obsługa komend od STM32 (połączenie, granie)
- **Brak ścieżki odbioru ramek BT na ESP32:** parser `i2cReceivedDataParser` nie ma `case I2C_COMMAND_GROUP_BTAUDIO`; `bt_audio_sink` nie ma kolejki ani taska. Wzorzec: LED – `Leds_backlight` (`ParserDataToLedsDataQueue`, `QueueSendDataToLedTask()`, w parserze + `vTaskResume(handlerTask_ledDisplay)`); silnik – `StepperOptoPowerOFF` + task `stepperMotorDataParser`.
- Dodać: On / Off BT (`btAudioDeviceOn/Off`), komendy odtwarzania (`audioSinkCommand` → metody `btAudio*`, dziś `protected`), **żądania stanu** (STM32 pyta → `sendToMaster*()`; subcommand(y) „request” do zaprojektowania).
- Obiekt `testBT` **lokalny w `app_main`** – parser nie ma dostępu → `static bt_audio_sink btAudioObject(...); pBtAudio = &btAudioObject;` (jak `pMotor`/`pLedDisplay`). Uwaga S2: start BT czeka na `I2C_LINK_UP`.
- `testBT.btAudioDeviceOn()` przy starcie – docelowo On/Off decyduje STM32 (menu).
- Błędy połączenia z telefonem (nieudany reconnect, `ESP_AVRC_PLAYBACK_ERROR`, rozłączenie w trakcie grania) – co raportować do STM32.
- Opcjonalnie: pozostałe pola stanu (metadane, głośność, pozycja) – nowe subcommandy, jeśli STM32 potrzebuje.

### 4.3 STM32 – obsługa komunikatów BT (odbiór ZROBIONY)
- Wysyłka STM32 → ESP32 (On/Off, Play/Next…, żądania `get...()`) w `btAudioDevice` przez `pi2cMaster->getTransmitQueue()`. `get...()` = TYLKO żądanie; odpowiedź asynchronicznie przez parser → struktura → `is...()`; jak potwierdzić odpowiedź – do ustalenia.
- Reakcja na rozłączenie telefonu; odpytywanie stanu BT przy braku połączenia; przełączanie źródła dopiero po `highZenabled` / OFF (wspólna szyna I2S do DAC).

### 4.4 STM32 – menu Bluetooth: Init / ReturnInit / DestroyInit + klawisze
- Węzeł „Bluetooth” (`menu_radioMenu.cpp` ~75) → `radioMenuAudioBluetooth_Init / _ReturnInit / _DestroyInit` (`menu_radioMenu_audio_bluetooth.cpp`, szkielet).
- Init → On BT; DestroyInit → Off (czekać na high-Z/OFF); ReturnInit → stan odświeżony. Klawisze: Play/Pause, Next, Previous, FF/Rew.
- Zabezpieczenia komend odtwarzania po OBU stronach; błędy połączenia BT (menu / LED?).

### 4.5 Na koniec: usunięcie BTstack – **ZAPYTAJ UŻYTKOWNIKA**
- `app_main.cpp` (`#if USED_BLUETOOTH_STACK == USE_BTSTACK …`, `//TODO: ten stosu susunąć`), include `a2dpSikn/…`, `hwConfigFile.h` (`USE_BTSTACK`), `Components/btstack/`, `main/a2dpSikn/`, `main/CMakeLists.txt`. Zapytać: usunąć / zakomentować / zostawić za `#if`.

### 4.6 Drobne (zgłoszone, czekają na decyzję)
- ESP32: destruktor `i2cEngin_slave` nie usuwa kolejek (obiekt `static`, bez skutku).
- ESP32 `NVSeeprom.cpp` ~570: nieaktualny numer linii w komentarzu.
- `bt_audio.cpp`: wcięcie w `btAudioNext()`; literówki w nazwach (`Transision`, `Intrrrupt`, `EXECUTALBE_…`, `ereaseAndInit`, `EQUIALISER`, `INTERRUP_REQUEST`, `highZenablet`) – tylko jeśli użytkownik zechce.
- Pliki `bt_audio — kopia.cpp/.h` – do decyzji użytkownika (niekompilowane).
- **STM32 – `malloc`/`free` newlib prawdopodobnie NIE thread-safe** (`configUSE_NEWLIB_REENTRANT 1`, brak `__malloc_lock`/`__malloc_unlock`); `new`/`delete` `pData` w kilku taskach → ryzyko rzadkiego uszkodzenia sterty. `new` idzie na stertę newlib, nie FreeRTOS.
- **STM32 – parser może stać do 700 ms:** `keyboardToRadioMeny()` ignoruje wynik `queueRadioMenuKbrdSend()` (czeka do 700 ms).
- STM32 `device_StepperOptoPowerOFF.cpp` ~59-74: luźne deklaracje funkcji i powtórzone `#define MOTOR_SUBCOMMAND_*`.
- ESP32 `keyboard.cpp`: `vTaskSuspend()` z ISR (`#warning`, bug z dawnej analizy) – otwarte.
- **SPRZĘT (następna wersja płytki):** BUT_1 = GPIO36, BUT_2 = GPIO39 – errata ESP32 (szpilki przy BT); programowo odfiltrowane; docelowo inne GPIO albo filtr RC (np. 10 kΩ / 10 nF). Linia resetu ESP32 ze STM32 i GPIO power off – użytkownik dorobi.

---

## 5. DO ZROBIENIA – I2C / ogólne
- `ESP_I2C_BUS_DELAY` 7 ms – próba zmniejszenia osobnym krokiem, z testem szybkich serii ramek LED.
- Opcja (niezaakceptowana): mutex szyny I2C → mutex rekurencyjny.
- si4689: obrazy ~520 kB, I2C1 ~100 kHz → ~48 s ładowania; `HOST_LOAD` porcjami, oddawać mutex szyny po porcji; rozważyć 400 kHz lub SPI flash.
- ESP32 (znane): okno między callbackiem a ponownym `i2c_slave_receive()` dla RX (stąd `ESP_I2C_BUS_DELAY`).
- Migracja ESP32 na ESP-IDF 6.x – **na sam koniec** (usuwa błąd sterownika I2C slave 5.2 i obejście: ramka max 32 B).
- Decyzje użytkownika: printfy DIAG ESP32 zostają; IWDG – nic nie robimy; `adapter speed` 12000 (przy problemach 2000).
- **Ostatni krok projektu:** usunąć ten plik z repozytorium.

---
---

## ZROBIONE – fakty potrzebne dalej (szczegóły: historia gita)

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

### STM32 – odbiór ramek stanu BT z ESP32 (2026-11-23)
- Stan BT w `radioStruct.audioDevices.bluetooth` (`btAudioState`), pisze WYŁĄCZNIE `btAudioDevice` (`device_btAudio.{h,cpp}`, `processReceivedData()` – `switch` po `BT_SUBCOMMAND_STATE_*`).
- **Konwencja:** `is...()` = od razu ostatni stan z lokalnej struktury; `get...()` = (4.3) tylko żądanie do ESP32.
- Parser: `case I2C_COMMAND_GROUP_BTAUDIO` → `parserFunction::btAudioToBtAudioDevice()` – przetwarzanie w locie, tylko zapis stanu i log; reakcje – w menu (4.4).

### ESP32 – Bluetooth `bt_audio_sink` (2026-11-21/22, `bt_audio.{h,cpp}`)
- `btConnectionState` (prywatna) – cały stan BT; callbacki biblioteki = prywatne metody statyczne (`static bt_audio_sink* instance`), tylko zapis do struktury + metoda wysyłająca.
- Publiczne `sendToMasterDeviceOnOffState()`, `...ConnectionState()`, `...AVRCPlayStatus()`, `...I2sPinsState()` (ramki zerowane `= {}`); `setI2sPinsState()` – jedyne miejsce zmiany stanu pinów.
- On/Off: sink i I2S tworzone RAZ, potem `start()` / `end(false)`; guardy podwójnego On/Off.
  **Off:** `end(false)` → `esp_bt_gap_set_scan_mode(NON_CONNECTABLE, NON_DISCOVERABLE)` → brakujące DISCONNECTED / STOPPED → zerowanie sesji → `i2sNotConfigured` → **high-Z** → `highZenabled` → **OFF** (high-Z ZAWSZE przed OFF – wspólna szyna I2S do DAC).
  **On:** high-Z off → `i2sNotConfigured` → `begin(cfg)` → `i2sConfigured` → `start()` → ON → migawka. Konstruktor: high-Z jako PIERWSZE, potem `btAudioDeviceOff()`.
- Auto-reconnect tylko podczas On (`BluetoothA2DPSinkExt` przywraca adres przed `start()`); guardy komend AVRC przy BT wyłączonym.
- Protokół: `i2sPinStates : uint8_t` + `static_assert`; `BT_SUBCOMMAND_STATE_DEVICE_ON_OFF 0x00`, `_CONNECTION 0x01`, `_AVRC_PLAY_STATUS 0x02`, `_I2S_PINS 0x03`. HFP wyłączony w `sdkconfig`, GAP musi zostać.
