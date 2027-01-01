# KONTEKST: Mustang Radio – I2C / łącze STM32 ↔ ESP32 (komunikacja, synchronizacja, obsługa błędów, power off)

> **Dla Claude:** przeczytaj cały plik przed pracą. Zasady pracy (sekcja 0) obowiązują we wszystkich wątkach. Numery linii orientacyjne – przed zmianą czytaj aktualny plik.
> Stan na **2026-12-27**: łącze, obsługa błędów I2C, filtr SCL/SDA i power off działają (test HW). Otwarte sprawy – sekcja 5. Znane błędy: `KONTEKST_ZNANE_BUGI.md`.
> Szczegóły zamkniętych kroków – historia gita: `git show 556f922e:KONTEKST_I2C.md` (przed odchudzeniem), `git show 235d0220:KONTEKST_I2C.md` (stan S1), `git show f9fa2881:KONTEKST_BLUETOOTH.md` (BT; opis też w klasach `bt_audio_sink` / `esp32BtControl`).

---

## 0. Zasady pracy z użytkownikiem (OBOWIĄZKOWE)

1. **Nigdy nie zmieniaj kodu z własnej inicjatywy.** Kolejność: ustalenia (tylko otwarte kwestie) → plan → **krok: co i dlaczego + diff w czacie (ścieżka + numery linii)** → wyraźna akceptacja → dopiero wtedy edycja.
2. **Krok po kroku:** jedna logiczna zmiana = jeden krok = osobna akceptacja. **Każdy krok kończy się stanem do wgrania i testu na sprzęcie** (lista testu, czekać na wynik).
3. **Akceptacja musi być jednoznaczna** („akceptuję”, „tak, wprowadź krok X”). „Poprawmy to”, „dodaj X” = dopisanie do planu, **NIE akceptacja diffa**.
4. **Nie usuwaj kodu bez pytania** (także „duplikatów”). Zakomentowany kod użytkownika zostaje. Kod, który przestaje być potrzebny w ramach kroku – usunąć (bez martwych resztek), ale powiedzieć to w opisie kroku.
5. Problemy zauważone przy okazji – **zgłaszaj, nie poprawiaj**.
6. Reużywaj istniejący kod; styl jak w otoczeniu (taby, komentarze po polsku), porządna dokumentacja nowych metod (`@brief` na STM32, blok `/*--- … Parameters/Returns ---*/` na ESP32). Bez nowych funkcji / zmiennych / enumów, jeśli nie trzeba.
7. Asercje: **operacja zawsze poza makrem, w `assert`/`configASSERT` tylko sprawdzenie wyniku** (w ESP-IDF `assert` przy NDEBUG wykonuje wyrażenie, na STM32 – NIE).
8. Spójność STM32 ↔ ESP32: enumy w ramkach I2C jako `typedef enum : uint8_t` we wspólnym pliku; komendy jako `#define` DUŻYMI LITERAMI z `_`.
9. Podczas debugowania na żywo pytaj zwykłym tekstem (nie narzędziem wielokrotnego wyboru).
10. Commit / push / merge – **tylko na prośbę użytkownika**. Przed commitem **zaktualizuj plik kontekstu** (ten sam commit); zrobione → krótko (tylko fakty potrzebne dalej).
11. **„Zaczynamy krok X” = pokaż diff kroku X w czacie i czekaj.** Odpowiedzi na pytania projektowe nie są zgodą na pisanie kodu.
12. **Wzorce z TEGO SAMEGO kontrolera:** na STM32 jak w kodzie STM32, na ESP32 jak w ESP32.
13. **Pamięć dynamiczna:** w każdym kroku wskaż właściciela `pData` i gdzie jest zwalniane – po użyciu ORAZ na każdej ścieżce błędu. **`i2cQueue4DynamicData::QueueSend()` przy niepowodzeniu SAM zwalnia `pData`** – wywołujący NIE zwalnia (podwójne zwolnienie). Parser ESP32: `pData` zwalniany w tej gałęzi `switch`, w której kończy się życie ramki.
14. **Nazwy blokad:** uchwyt/metoda mutexu ma „Mutex” w nazwie, nie „Semaphore”.
15. **`new`:** zawsze `new (std::nothrow)` + `assert`/`configASSERT` (albo `if` + obsługa) – wyjątki C++ wyłączone. `pData` zawsze jako `char[]` (`QueueDeleteDataFromPointer()` – `delete[] (char*)`). **Bez `new` / `malloc` / `free` w przerwaniach.**
16. **Każda nowa struktura ramki `i2cFrame_*`** – `static_assert(sizeof(...) <= I2C_FRAME_MAX_LEN)` pod definicją.
17. **Priorytety tasków** zawsze `tskIDLE_PRIORITY + N`, nigdy `configMAX_PRIORITIES - N`.
18. **Testy ścieżek błędów – wstrzykiwanie debuggerem** (gdb / OpenOCD), bez tymczasowego kodu testowego.
19. **Oszczędzać tokeny, pracować na oryginalnym repo (użytkownik 2026-12-29):** bez kopiowania projektu; diff raz w czacie → akceptacja → zapis w repo → kompilacja w repo. Czytać tylko potrzebne fragmenty plików. Diffa sprzed kompilacji nie opisywać jako sprawdzonego.
20. **Nieudany Init urządzenia (użytkownik 2026-12-29) – jedna zasada dla wszystkich (audio i peryferia):** log, potem `assert` (debug: radio staje); z `NDEBUG` (release): usunąć obiekt, wskaźnik `nullptr`, led3 **czerwona** (`COLOR_RED`), zostać w tym menu – bez samoczynnego przejścia dalej. Kolor ustawia tylko `xxx_Led3Refresh()` (obiekt nie istnieje → czerwona); `ReturnInit` i klawisze muszą działać przy braku obiektu. Wzór: SD (`menu_radioMenu_audio_sd.cpp`). DO ZROBIENIA: `NDEBUG` w konfiguracji Release STM32 (dziś brak, `assert` staje zawsze). BT – zrobione 2026-12-29 (niesprawdzone na radiu).

---

## 1. Środowisko i testy

| | |
|---|---|
| ESP32 | `02_Firmware/01_ESP32/HMI_and_bluetooth` – **ESP-IDF 5.2.8** (`C:/esp/release-v5.2/esp-idf`, narzędzia `C:\Espressif`), Espressif-IDE, **ESP32-A2DP 1.8.8** + arduino-audio-tools 1.2.1 |
| STM32 | `02_Firmware/02_STM32/Radio_main` – STM32H7A3RITx, STM32CubeIDE 2.0.0 (CubeMX 6.11.1, FW_H7 V1.11.2 – przy pytaniu o migrację „Continue”), HAL, FreeRTOS 10.3.1 |
| Pliki wspólne | `HMI_and_bluetooth/main/common/` (`comunicationProtocol.h`, `comunicationStructures.h`, `comunicationLink.h` – opis mechanizmu łącza, `i2c_slave_master_queueClass`, checksum) – kompilowane w obu projektach (STM32 – linki w `.project`). Plik otwarty w IDE ze starą treścią potrafi nadpisać zmiany – zamknąć przed edycją |
| Build | STM32: `make -j8 all` w `Radio_main/Debug` (toolchain + make z pluginów CubeIDE; nowy plik .c/.cpp → `Debug/.../subdir.mk` + `objects.list` ręcznie albo Refresh w CubeIDE). ESP32: PowerShell `. C:\Espressif\tools\Microsoft.release-v5.2.PowerShell_profile.ps1; idf.py build` |
| Porty | COM10 = ESP32 (CP210x, **115200**; ROM boot `ets…` 115200 – krzaki na początku), COM5 = STM32 (ST-Link VCP, 115200). pyserial: **przed `open()` `rts=False`, `dtr=False`** (inaczej ESP32 w resecie) |
| Wgrywanie STM32 | `STM32_Programmer_CLI -c port=SWD mode=HOTPLUG -w <elf> -v -rst`; czasem `failed to erase memory` – ponowić. **`-halt` NIE trzyma rdzenia**; trwały halt = OpenOCD w tle (`interface/stlink.cfg`, `target/stm32h7x.cfg`, `-c init -c halt`, tcl 6666), kończyć `resume` + `shutdown` |
| Wgrywanie ESP32 | **Najpierw trwały halt STM32** (programowanie sieje na I2C/INT). J-Link + OpenOCD w `build`: `program_esp_bins . flasher_args.json verify reset exit`, `adapter speed 2000`. J-Link wymaga WinUSB na Interface 2 (Zadig). **Oba IDE ZAMKNIĘTE** (sprawdzić `tasklist`). Przerwane wgrywanie = pusta aplikacja → odzyskanie: BOOT + EN, `python -m esptool --chip esp32 -p COM10 -b 460800 --before no_reset --after hard_reset write_flash --erase-all @flash_args` (kasuje NVS – parowanie BT) |
| Debug ESP32 | gdb 12.1 (`xtensa-esp32-elf-gdb`); w IDE `${GDB_CLIENT_EXECUTABLE}` = gdb 16.3 → „Process not Terminated”. W gdb **bez wywołań funkcji w `printf`**. Pułapka zatrzymuje oba rdzenie – zmienia czasy (szybkich zdarzeń I2C nie da się nią śledzić; lepszy log). Watchpoint usuwać przed końcem sesji (inaczej Guru). Zabity OpenOCD zostawia rdzeń zatrzymany – kończyć `resume` / `reset run` |
| Skrypty testów | scratchpad sesji (logger dwóch portów, `stm_inject.py` / `esp_inject.py` – wstrzykiwanie gdb, `flash_only.py` – halt STM32 + wgranie ESP32) |
| Słownik pisowni | `C:\Users\dbank\eclipse_slownik_pl.txt` (Eclipse → Spelling → User defined dictionary, UTF-8) |

---

## 2. Łącze STM32 ↔ ESP32 – jak działa (fakty potrzebne dalej)

Pełny opis mechanizmu: `common/comunicationProtocol/comunicationLink.h`. Kod łącza: STM32 `esp32Link` (`comunication_esp32Link.{h,cpp}`, task `i2cLink` → `supervise()` co 1 s), ESP32 `stm32Link` (`i2c_engine/i2c_link_stm32.{h,cpp}`); transport (I2C) osobno: STM32 `i2cMaster` + `esp32_i2cComunicationDriver`, ESP32 `i2cEngin_slave`.
- **Ramki:** nagłówek `i2cFrame_commonHeader` (3 B: `crcSum`, `commandGroup`, `dataSize` = długość CAŁEJ ramki). Długości: klawiatura 5, BT 5, SYSTEM 10, silnik 12, LED 21 B. ESP32 → STM32 zawsze odczyt 32 B (`I2C_FRAME_LEN_ESP32_TO_STM32`; ESP32 wykrywa odczyt po `tx_fifo_cnt == 0`); `I2C_FRAME_MAX_LEN` = 31 (32 B przekręca 5-bit `rx_fifo_end_addr`). Obejście sterownika IDF 5.2: odbiór slave max 32 B (`I2C_SLAVE_DRIVER_RECEIVE_LEN`).
- **SYSTEM:** `SYNC 0x01` (STM32 → ESP32), `SYNC_ACK 0x02`, `KEEPALIVE 0x03`, `KEEPALIVE_ACK 0x04`; boot ID 16 bit (STM32 RNG, ESP32 `esp_random()`), `echoBootId` w ACK. Inicjuje zawsze STM32. KEEPALIVE co 1 s; STM32 DOWN po 5 brakach ACK; ESP32 DOWN po 5 s bez KEEPALIVE (sprawdza `downLedsTask` – bez timera FreeRTOS); SYNC w DOWN co 1 s. Czasy wspólne dla obu układów: `I2C_LINK_SYNC_PERIOD_MS`, `I2C_LINK_KEEPALIVE_MISSES_TO_DOWN`, `I2C_LINK_KEEPALIVE_TIMEOUT_MS` w `comunicationLink.h`.
- **Zmiana boot ID** = restart drugiej strony → DOWN + ponowny SYNC. ESP32 przy nowym boot ID STM32: `setDown` (high-Z I2S + BT Off).
- **Bramki (obie strony, w DOWN tylko ramki SYSTEM):** STM32 `masterTransmitData` / `parseReceivedData`; ESP32 `i2cSendDataToTransisionQueue` + druga bramka w `i2cSlaveTransmit`. Odrzucone ramki – podsumowanie co 1 s. ESP32 UP dopiero po ODCZYTANYM przez STM32 `SYNC_ACK`.
- **Po UP:** STM32 klawisz wirtualny `ESP32_LINK_RESTORED_VIRTUAL_KEYBOARD` → task menu → `ReturnInit` bieżącego urządzenia (diody, silnik, BT od nowa). Stan menu zmienia tylko task menu (bez mutexu).
- **Jakość łącza:** ESP32 7 błędów wysyłki z rzędu (`I2C_LINK_TX_ERRORS_TO_DOWN`) → DOWN; 7 błędów CRC z rzędu (`I2C_LINK_CRC_ERRORS_TO_DOWN`, obie strony) → DOWN. Każdy błąd CRC / timeout – log.
- **ESP32 w DOWN:** karuzela na led3 (`stm32Link::downLedsTask`, co 500 ms, także od startu do pierwszego SYNC), klawisze odrzucane, high-Z I2S + BT Off od razu. **ESP32 nie wyłącza się sam** – tylko długie POWER w DOWN → lokalny power off (`powerOff.cpp`, MCP23008 GP1).
- **Led3 od strony STM32 (stan źródła):** parser zapisuje stan i woła `parserFunction::led3RefreshToRadioMenu(swój enum)`, NIE ustawia koloru; kolor liczy `xxx_Led3Refresh()` aktywnego urządzenia w tasku menu. Pełny opis: komentarz tej funkcji w kodzie.
- **Power off:** STM32 PA0 = `PS_Sust_STM32` (Push-Pull, Pull-down, Low; **High = wyłączenie**), ESP32 MCP23008 GP1. STM32 `device_powerOff.{h,cpp}` `radioPowerOff(pMenu, reason)`: DestroyInit → (UP: NVS – todo) → pusta kolejka TX → PA0 High. **DOWN 30 s → power off tylko w Release** (`I2C_LINK_DOWN_TO_POWER_OFF_MS`, klawisz `ESP32_LINK_LOST_POWER_OFF_VIRTUAL_KEYBOARD`; w Debug tylko log). **COM ESP32 (COM10) zasila wspólną szynę `+3V3`, więc po puszczeniu przekaźnika oba układy działają dalej** – dlatego po `POWER_OFF_GPIO_RELEASE_MS` (2 s, `comunicationProtocol.h`, wspólne) PA0 wraca na Low, a GP1 na 0; bez tego Power ON nie włączy przekaźnika aż do odpięcia COM. STM32 po powrocie PA0 robi `Init` bieżącego urządzenia (nie `ReturnInit` – `DestroyInit` BT usuwa obiekt) i menu działa dalej. Power ON działa sprzętowo, bez udziału MCU. **Zawieszone menu (C2):** długi POWER uzbraja w parserze termin `POWER_OFF_DEADLINE_MS` (8 s); gdy menu nie skończy, task `i2cLink` sam daje PA0 High (`radioPowerOffDeadlineCheck()`), bez `DestroyInit`.
- **DECYZJA 2026-12-07: BEZ RESETÓW MCU** – żaden MCU nie resetuje drugiego ani siebie przy błędach łącza; wystarcza DOWN → SYNC → UP + ReturnInit.
- **Taski czekające na UP:** task menu STM32. ESP32: BT nie startuje sam (włącza go STM32 komendą).
- **Release:** STM32 headless build CubeIDE (`-build Radio_main/Release`), Release ma `-u _printf_float` / `_scanf_float` (bez nich `abort()` w `feedPrintf`), asserty aktywne (bez `NDEBUG`). ESP32 „Release” = `-Os` budowany poza repo – konfiguracja produkcyjna do decyzji. Makefile w `Release/` jest generowany i bywa nieaktualny (np. brak reguły dla usuniętego pliku) – odświeżyć headless buildem albo poprawić `subdir.mk` + `objects.list`. **W Release zatrzymanie ESP32 na > 30 s wyłącza radio** – do pracy wgrywać Debug.

---

## 3. Obsługa błędów I2C (E0–E7, 2026-12-15) – zasady i mapowanie

- **JEDEN handler na stronę:** STM32 `i2cMaster::i2cErrorHandler(addr7, i2cErrorType, detail)` – `switch` po adresie slave, w nim po rodzaju (nowy slave: si468x, TDA741x, EEPROM 24C16/08 – nowy `case` adresu); ESP32 `i2cEngin_slave::i2cErrorHandler(i2cErrorType, detail)` – TYLKO rola slave (master MCP23008 poza handlerem). Handler: licznik `errorCounter[]`, log, **ZWRACA akcję – wykonuje WYWOŁUJĄCY** (właściciel `pData` i stanu). Błędy łącza (CRC, KEEPALIVE, błędy wysyłki ESP32) – w klasach łącza, poza handlerem.
- **Numery w logu** `I2C master log: ERROR addr:0x3c type:<n> detail:0x… count:<n> -> action:<n>`: `i2cErrorType` / `i2cErrorAction` w `comunicationStructures.h`; `detail`: kod HAL / ISR / długość / `(grupa << 8) | podkomenda`.
- **ZASADA logów (2026-12-23):** zwykły komunikat = sam TAG (`I2C master log:`), błąd = TAG + `ERROR` (`I2C master log: ERROR`) – na COM5 / COM10 wystarczy szukać słowa `ERROR`. Pojedynczy NACK – bez `ERROR`; po wyczerpaniu ponowień `ERROR addr:… TX/RX: no ACK after 4 attempts` (loguje metoda transmisji, nie handler). Z `ERROR` także: STALL, błąd CRC (obie strony), nieudana wysyłka ESP32 (`frame dropped`). Bez `ERROR`: `link UP` / `link DOWN`, SYNC, `KEEPALIVE_ACK missing`, `BUS RECOVERY`.
- **Mapowanie błąd → akcja:** w kodzie `i2cErrorHandler()` (obie strony), odzyskiwanie szyny: `i2cBusRecovery()`. Walidacja `dataSize == sizeof(ramki grupy)` po obu stronach musi zostać (krótsza ramka = odczyt poza buforem); ESP32 `CONFIG_I2C_ISR_IRAM_SAFE=y`.
- W testach NACK **nie używać adresów 0x50–0x57** (EEPROM). Opis wykonanych testów: historia gita (`8f6d3060`).
- **Filtr zakłóceń SCL/SDA w slave ESP32:** sterownik slave v1 w IDF 5.2.8 NIE włącza filtra (w `i2c_slave.c` jest tylko komentarz, że to robi; master ma `glitch_ignore_cnt = 7`). Bez filtra ESP32 gubi synchronizację bitów: serie NACK, BERR / ARLO, błędy CRC, zła długość ramki, timeouty, DOWN/UP; reset STM32 nie pomaga. Naprawa: `i2c_ll_master_set_filter(&I2C0, 7)` w konstruktorze `i2cEngin_slave`, zaraz po `i2c_new_slave_device()` (mimo „master” w nazwie – rejestry wspólne, 7 cykli APB ≈ 87 ns). **ZASADA: filtr musi zostać włączony – sprawdzić przy każdej zmianie IDF / sterownika / inicjalizacji slave.** Podgląd na działającym układzie (J-Link): `0x3FF53050` (SCL), `0x3FF53054` (SDA) = `0xF`. Testy: bez filtra 83 błędy / 35 s, z filtrem 0; 8 scenariuszy reset / halt STM32, ESP32 i obu – 0 CRC, łącze wraca; NACK tylko, gdy ESP32 stoi lub startuje. Nie usuwały błędów: NOSTRETCH off, SDADEL F, 50 kHz (tylko mniej). STM32 I2C1 „Clock No Stretch Mode” w CubeMX = Disabled (od 2026-12-23; w trybie master tak ma zostać).
- **ZASADA: żadnego `printf` w tasku „I2C slave rx” (ESP32) przy zwykłej ramce.** Task uzbraja odbiór (`i2c_slave_receive`) dopiero po pobraniu następnego zdarzenia, więc blokujący log (~20 ms) przy seriach ramek co `ESP_I2C_BUS_DELAY` (7 ms) gubi ramki mimo ACK (objawy: `DIAG Reception NOT to me`, NACK, BERR). Przy seriach ramek pamiętać o czasie przetwarzania w ESP32.
- **ZASADA (2026-12-30): przerwanie I2C slave ESP32 i taski „I2C slave rx” / „I2C slave tx” zawsze na JEDNYM rdzeniu** (`I2C_SLAVE_CORE` = 1; na rdzeniu 0 pracuje BT). Inaczej błąd sterownika IDF 5.2: `s_i2c_handle_complete()` budzi task odbioru, a dopiero potem wyłącza przerwania odbioru; task na drugim rdzeniu uzbraja odbiór wcześniej i przerwania zostają wyłączone na stałe. Objaw: ESP32 żyje i pisze w logu, ale na każdą ramkę odpowiada NACK, łącze DOWN aż do resetu ESP32 (led1 i led2 gasną, na led3 karuzela). Rozpoznanie przez J-Link: `int_ena` (0x3FF53028) = 0, `status_reg` (0x3FF53008) = 0x5002000 (RX FIFO 32 z 32). Naprawa: `i2cSlaveDriverInstallTask()` w `i2c_engine_slave.cpp`, `xTaskCreatePinnedToCore` w `app_main.cpp`. Test: 20 µs opóźnienia wstrzyknięte w RAM w miejsce wyścigu, KEEPALIVE co 30 ms: stara wersja głucha po 2 s (te same rejestry), nowa 60 s bez NACK.
- **Logi ESP32 przez task printujący (2026-12-16):** wspólna klasa STM32 / ESP32 `main/common/myPrintfTask/` (STM32 – link w `.project`). **ZASADA: na ESP32 `pPrintf->feedPrintf(...)` (bez `\n` na końcu) zamiast `printf`** – kolejka (`PRINTF_TASK_QUEUE_LEN` 64), task „Printf” (`tskIDLE_PRIORITY + 1`, stos 3 KB, zapas ~2 KB), `PRINTF_FEED_TIMEOUT_MS` 0 (task logujący nie czeka; pominięte logi liczone i wypisane „N log(s) dropped”). Bezpośredni `printf` tylko: przed utworzeniem `pPrintf` (start `app_main`, `i2sHighImpedanceEnabled` warunkowo), ścieżki awaryjne z restartem, kasowanie NVS, power off. Konsola **115200**: `sdkconfig` + `sdkconfig.defaults` (`CONFIG_ESP_CONSOLE_UART_CUSTOM=y`, `CONFIG_ESP_CONSOLE_UART_BAUDRATE=115200`) ORAZ liczba w `init_uart()` (`app_main.cpp`) – **ta sama wartość w obu miejscach**. Testy 2026-12-16: start bez panic, 6 resetów STM32 + 3 ESP32 – led3 OK, 0 `NOT to me`, 0 dropped. Uwaga: CP210x (COM10) potrafi się zawiesić przy resecie / wyłączeniu ESP32 (Windows: „Urządzenie … nie działa”) – przełożyć USB.

---

## 4. Fakty i zasady z kodu (muszą zostać)

- **Mutexy:** blokada zasobu = mutex (Give tylko właściciel, nie w ISR), sygnalizacja = semafor. STM32: `handle_i2cBusMutex`, `peripheryMenu_TimeoutCounterMutex`, `peripheryMenu_TaskSuspendAllowedMutex` (task timeoutu bierze go tylko na chwilę; task menu zawiesza task timeoutu TYLKO trzymając go; kolejność: TaskSuspend → licznik); ESP32: `handlerMutex_ledDisplay_Backlight`, `xI2CMasterMutex`.
- **Obiekty:** `static` lokalny w funkcji + globalny wskaźnik `pX = &obiekt`; najpierw wszystkie obiekty, potem taski. Parser STM32 odrzuca klawisz przed utworzeniem `pRadioMenu` (log). EXTI: guard `esp32I2cInitialised && pESP32 != nullptr`.
- **STM32 sterta newlib:** własne `__malloc_lock` / `__malloc_unlock` (`tasksFunctions.cpp`) + `configASSERT(!xPortIsInsideInterrupt())`.
- **STM32 klawisze z ESP32:** do kolejki menu czekają max `MENU_KBRD_QUEUE_PARSER_TIMEOUT_MS` (50 ms) – przy pełnej kolejce gubione z logiem; wirtualne łącza / powrót z peryferiów – 700 ms.
- **ESP32 klawiatura:** szpilki na GPIO36/39 przy BT odfiltrowane w `button_isr_handler`; long press – flaga `longPressFeederStop` + notyfikacja (bez `vTaskSuspend` z ISR).
- **ESP32 silnik / MCP23008:** taski silnika zawieszają się SAME (`vTaskSuspend(NULL)` poza transakcją); zmiany OLAT przez `MCP23008::updateOLAT()` pod jedną blokadą.
- **ESP32 diody:** RMT `mem_block_symbols = 320`; task diod czeka na kolejce (bez `vTaskSuspend`), diody ciągłe ponawia co 1 s; po każdej ramce 300 µs przerwy (LED-1 w `KONTEKST_ZNANE_BUGI.md`).
- Adres **0x50 na szynie STM32 = EEPROM 24C16 / 24C08** (bloki 0x50–0x57).

---

## 5. DO ZROBIENIA / OTWARTE – I2C i ogólne

- **Logi `i2c slave transmit IDLE / PACKAGE_DATA_IN_TRANSMITION / PACKAGE_DATA_TRANSMITED`** (ESP32 `i2cSlaveTransmit()`, 2–3 linie na każdą ramkę do STM32) – decyzja o usunięciu PO zakończeniu prac I2C (polecenie użytkownika 2026-12-16); razem z nimi martwe stałyby się `txQuietFrame`, `isTimeToPrintTxState`, `stm32Link::isKeepaliveFrame()`. Log błędu (`frame dropped`) zostaje.
- **Power ON z wpiętym COM przy łączu UP (obserwacja 2026-12-26, do decyzji):** ESP32 działa, więc przycisk Power jest też klawiszem VOL: krótkie wciśnięcie przełącza urządzenie, a **przytrzymanie = długie POWER, czyli ponowne wyłączenie po puszczeniu**. Bez COM problemu nie ma (ESP32 startuje i czeka na puszczenie przycisku).
- Pojedynczy `DIAG Transmition NOT from me` (ESP32) przy power off STM32 (2026-12-16, 10:05:19 – tuż przed `POWER long press`): STM32 czytał z ESP32 bez danych do wysłania; bez skutków – do obserwacji.
- **Pomysły BT (opcjonalne, z zamkniętego kontekstu BT):** metadane / głośność / pozycja utworu do STM32 (pola są już w `btConnectionState`, brak podkomend); losowe odtwarzanie / powtarzanie (AVRC player settings, `esp_avrc_ct_send_set_player_value_cmd` – sprawdzić, czy telefon obsługuje); lepsze kodeki – dopiero ESP-IDF ≥ 6.1 + ESP32-A2DP ≥ 1.8.12 (dziś SBC); BT-1 przez pozycję utworu (`KONTEKST_ZNANE_BUGI.md`).
- **Diody WS2812B, 3,3 V → 5 V:** bufor 74AHCT1G125 na płytce LED final (decyzja 2027-01-01), na płytce HMI Q3 / R42 / R43 niewlutowane. Opis, kable i zmiana w programie: LED-1 w `KONTEKST_ZNANE_BUGI.md`.
- **Źródło zakłóceń na SCL/SDA – nieustalone** (filtr usuwa skutek): oscyloskop na SCL przy ESP32 (czas narastania, szpilki); możliwości: wolne zbocza przy podciąganiu 10 kΩ (R6, R7, R17, R18; spróbować 4,7 kΩ), styk zworek J10 / J11. **Wersja final (2027-01-01): R6, R7 = 4,7 kΩ** (400 kHz: 2,2 kΩ), R17 / R18 DNP (druga szyna PB6 / PB7 nieużywana); na obecnej płytce 10 kΩ zostaje. Szacunek: 100–135 pF na szynie z EEPROM, ESP32, Si4689 i TDA7419, czyli przy 10 kΩ zbocze 0,85–1,15 µs wobec dopuszczalnych 1 µs.
- Filtr (2026-12-23) – do sprawdzenia: BT z podłączonym telefonem i odtwarzaniem, praca wielogodzinna.
- Liczniki `errorCounter[]` – tylko w logu; odczyt zbiorczy / akcje po N błędach z rzędu – do ustalenia.
- Wynik `setI2cAdressToAdressQueue()` (STM32, ignorowany) – do handlera przy okazji.
- ESP32: liczba odebranych bajtów z `rx_fifo_end_addr` zamiast długości z nagłówka (pomysł).
- `ESP_I2C_BUS_DELAY` 7 ms – próba zmniejszenia osobnym krokiem, z testem szybkich serii ramek.
- STM32 `configUSE_TIMERS 1` – nieużywany task timerów (1 KB) – do decyzji: wyłączyć w CubeMX.
- **DO ZROBIENIA (użytkownik 2026-12-29): odczyt i zapis I2C sekwencyjny, docelowo WSZĘDZIE** (Si4689, ESP32, TDA741x, EEPROM – wspólne metody `i2cMaster`) – jedna transmisja w kilku częściach, bez STOP pomiędzy (`HAL_I2C_Master_Seq_Receive_DMA` / `HAL_I2C_Master_Seq_Transmit_DMA`). **Najważniejsze przy Si4689**, bo tam wysyła się i czyta duże struktury. Kolejność: wspólne metody i Si4689, a gdy tam działa – przerobić pozostałe urządzenia, po jednym, każde z testem na sprzęcie.
  - **Odczyt:** odpowiedzi Si4689 mają zmienną długość. Część 1 = status i pole długości, część 2 = dokładnie tyle danych, ile trzeba, bez powtarzania komendy i czytania od początku.
  - **Zapis:** `HOST_LOAD` = krótki nagłówek komendy + duży kawałek obrazu; części mogą być w osobnych buforach. Bez sekwencji też się da (nagłówek i dane w jednym buforze).
  - **Wzór:** stary sterownik `02_Firmware/02_STM32/testowe/old/STM32_HAL_si468x-driver-main/Core/Src/Silelis_code/si468xCore.cpp`: `readDataFromsi468xDynamic_1stBatch()` (`I2C_NEXT_FRAME`) i `..._2ndBatch()` (`I2C_LAST_FRAME`). Nie kopiować wprost: nie sprawdza wyniku HAL i czeka w pętli bez limitu czasu. Zapis przez DMA miał tam uwagę „not working”, przyczyna nieznana.
  - **Opcja pierwszej części:** `I2C_NEXT_FRAME` albo `I2C_FIRST_AND_NEXT_FRAME` (tryb RELOAD – ciąg dalszy bez nowego startu). `I2C_FIRST_FRAME` nie ma RELOAD, więc nie nadaje się do dalszego czytania w tym samym kierunku. Potwierdzić w RM0455 i na sprzęcie.
  - **Co zmienić w `i2cMaster` (`comunication_i2cEngine.cpp`):**
    - `i2cDmaBuffer` ma 32 B, a `configASSERT` nie wpuści więcej → większy bufor w `RAM_DMA` (wolne ok. 8 KB, `KONTEKST_MP3.md` 9.8);
    - `I2C_MASTER_STALL_TIMEOUT_MS` = 50 ms to za mało: 4 KB przy 100 kHz trwa ok. 0,37 s → limit liczony z długości;
    - po części bez STOP HAL zgłasza `READY`, ale szyna jest nadal zajęta: mutex trzymać od pierwszej do ostatniej części, a przy błędzie w środku zawsze zakończyć STOP-em;
    - NACK: ponawiać całą sekwencję, nie samą część.
  - **Szyna jest wspólna z ESP32:** sekwencja blokuje ramki ESP32, a on czeka na odczyt najwyżej 500 ms (`ESP32_I2C_TX_TIMEOUT_MS`). Długość jednej sekwencji dobrać z dużym zapasem. Sekwencja sama nie przyspiesza szyny: duże obrazy skróci 400 kHz albo SPI flash (następny punkt).
  - **Ramki ESP32 → STM32 (na końcu, zmiana po obu stronach):** dziś odczyt zawsze 32 B (ramka + zera), celowo – opis przy `I2C_FRAME_LEN_ESP32_TO_STM32` w `comunicationProtocol.h`. Zapis STM32 → ESP32 ma już zmienną długość, tam nic się nie zmienia.
    - STM32: część 1 = 3 B nagłówka (`i2cFrame_commonHeader`), część 2 = `dataSize` − 3 B;
    - ESP32 (`i2c_engine_slave.cpp`, `i2cSlaveTransmit()`): `i2c_slave_transmit()` z prawdziwą długością ramki zamiast `sizeof(txFrame)`. Koniec odczytu poznaje po `tx_fifo_cnt == 0`, więc przy odczytaniu dokładnie całej ramki wykrywanie działa bez zmian;
    - zysk: krótsze zajęcie szyny (32 B ≈ 3 ms przy 100 kHz, ramka 8 B ≈ 1 ms), ważne głównie, gdy Si4689 ładuje obraz.
    Zysk mały, a ryzyko największe, więc przed zmianą sprawdzić:
    - przerwany odczyt zostawia bajty w TX FIFO ESP32 i następna ramka się przesunie: musi zadziałać istniejące czyszczenie po timeoucie (`i2c_ll_txfifo_rst()`);
    - zła długość w nagłówku (zakłócenia, np. 255) nie może trafić do części 2: najpierw kontrola zakresu, potem zakończenie transmisji STOP-em;
    - testy: serie ramek w obie strony, BT z telefonem, power off, wielogodzinna praca.
  - Krótkie urządzenia o stałej długości (np. TDA741x): jedna część z `I2C_FIRST_AND_LAST_FRAME`, czyli zwykła transmisja przez te same metody.
  - Długości odpowiedzi, największą porcję `HOST_LOAD` i wymagane przerwy (stary sterownik: 4 ms między zapisem a odczytem) sprawdzić w dokumentacji Si4689, nie z pamięci.
- si4689: obrazy ~520 kB przy ~100 kHz ≈ 48 s; `HOST_LOAD` porcjami z oddawaniem mutexu szyny; rozważyć 400 kHz / SPI flash. Opcja (niezaakceptowana): mutex szyny rekurencyjny.
- **ESP-IDF – DECYZJA 2026-12-09 (ostateczna):** zostaje 5.2.8 + sterownik slave v1 + ESP32-A2DP 1.8.8 (próba 1.8.12 / audio-tools 1.3.0 – wymaga IDF ≥ 5.3, cofnięta). Skutki: bez wsparcia Espressif od 08.2026, tylko SBC. Zmiana IDF tylko po decyzji użytkownika. **Przy KAŻDEJ zmianie IDF / biblioteki BT – zachować high-Z I2S** (start, Off, DOWN, power off; obsługa w naszej klasie BT, bez zmian w bibliotece).
- Decyzje: IWDG – nic; `adapter speed` 12000 (przy problemach 2000).
- Drobne (tylko jeśli użytkownik zechce): destruktor `i2cEngin_slave` nie usuwa kolejek; `NVSeeprom.cpp` ~570 nieaktualny numer linii; literówki (`Transision`, `Intrrrupt`, `EXECUTALBE_…`, `ereaseAndInit`, `EQUIALISER`, `INTERRUP_REQUEST`, `highZenablet`); pliki `bt_audio — kopia.*`; `main.c:37` literówka w `#include`; `tasksFunctionsLeds.cpp:69` nieużywana `blinkTime`.
- **Sprzęt (następna płytka):** BUT_1 / BUT_2 na GPIO36/39 – inne GPIO albo RC; linii resetu ESP32 ze STM32 – NIE będzie.
- **Ostatni krok projektu:** usunąć pliki `KONTEKST_*.md` z repozytorium.

## 6. Inne wątki – osobne pliki
Lista: `CLAUDE.md`, „Konteksty wątków”.
