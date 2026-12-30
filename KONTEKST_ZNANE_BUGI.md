# KONTEKST: Mustang Radio – ZNANE BUGI

> **Dla Claude:** lista znanych, świadomie niepoprawionych błędów (objaw, przyczyna, dlaczego nie poprawione, możliwe rozwiązanie). Zasady pracy: `KONTEKST_I2C.md`, sekcja 0. Przy poprawieniu błędu – przenieść wpis do historii gita (usunąć stąd).
> **Każdy wpis musi mieć** (wymaganie użytkownika 2026-12-29): objaw; **miejsce w kodzie** – układ (STM32 / ESP32), pełna ścieżka pliku, klasa i metoda, konkretny warunek / zmienna; przebieg krok po kroku; przyczynę; dlaczego nie poprawione; **jak naprawić** (co i w której metodzie zmienić); jak wymusić i sprawdzić. Szukać po nazwach metod i warunkach, nie po numerach linii (przesuwają się).
> Skróty ścieżek: **STM** = `02_Firmware/02_STM32/Radio_main/Core/`, **ESP** = `02_Firmware/01_ESP32/HMI_and_bluetooth/main/`.
> Stan na **2026-12-30**.

---

## BT-1: BUT3 (play / pause) po szybkim wznowieniu grania NA TELEFONIE

- **Objaw:** pauza na telefonie, wznowienie na telefonie szybciej niż ~2–4 s → pierwsze BUT3 nie pauzuje (ESP32 wysyła play), dopiero drugie BUT3 pauzuje.
- **Miejsce w kodzie (ESP32, `ESP/bt_audio/bt_audio.cpp` i `.h`, klasa `bt_audio_sink`):**
  - `btAudioPlayPauseToggle()` – decyzja: `playPauseTogglePlaying` true → `pause()`, false → `play()`. Tu widać skutek.
  - `onAudioStateCallback()` – jedyne miejsce, w którym telefon ustawia `playPauseTogglePlaying = true` (strumień `STARTED`). **Tu brakuje informacji o szybkim wznowieniu.**
  - `onAVRCPlayStatusCallback()` – `PAUSED` / `STOPPED` ustawiają false; `PLAYING` celowo nic nie zmienia.
  - `onPlayPosCallback()` – co 1 s zapisuje `btConnectionState.playPosMs`; na razie nikt z tego nie korzysta.
  - STM32 tylko wysyła komendę: `STM/Src/SileliS_code/menu_radioMenu_audio_bluetooth.cpp`, BUT3 krótko → `PlayPauseToggle`. Tam nic nie zmieniać.
- **Przebieg:** gra (true) → pauza na telefonie: AVRC PAUSED → false → wznowienie po ok. 1 s: strumień jeszcze nie stanął, więc nie ma nowego `STARTED` i zostaje false → BUT3 wysyła `play` do grającego telefonu (nic się nie dzieje) i ustawia true → drugie BUT3 pauzuje.
- **Przyczyna:** AVRC (standard) nie ma komendy toggle – przełącznik musi być po stronie radia. ESP32 decyduje wg własnego stanu: „pauza” ustawiają AVRC PAUSED / STOPPED, strumień SUSPEND, rozłączenie; „gra” – TYLKO start strumienia A2DP (STARTED). Po pauzie telefon wysyła strumień jeszcze 2–4 s, więc szybkie wznowienie nie daje nowego STARTED.
- **Dlaczego nie z AVRC PLAYING:** telefon wysyła FAŁSZYWE PLAYING 0,6–0,9 s po każdej pauzie (muzyka stoi) – nieodróżnialne od prawdziwego wznowienia. Filtr czasowy (PLAYING > 1,2 s po PAUSED = prawdziwe) – zrobiony i **odrzucony przez użytkownika** (2026-12-16).
- **Możliwe rozwiązanie:** sygnał „gra” z pozycji utworu (`onPlayPosCallback`, co 1 s – pozycja rośnie tylko przy graniu); najpierw sprawdzić, czy telefon wysyła pozycję także w pauzie. Zmiana w `onPlayPosCallback()`: gdy `play_pos` jest większe od poprzedniego `playPosMs` (porównać przed zapisem) → `playPauseTogglePlaying = true`. Uważać na pozycję wysłaną tuż po pauzie i na zmianę utworu.
- **Jak sprawdzić:** telefon gra przez BT; pauza i wznowienie na telefonie w ciągu ok. 1 s; BUT3 raz. W logu ESP32 powinno być `PlayPauseToggle -> pause`, dziś jest `-> play`. Powtórzyć ze wznowieniem po 5 s i z samą pauzą.

---

## BT-2: znany telefon nie łączy się z radiem, dopóki nie „zapomni” się go w telefonie (2026-12-30, 1 raz)

- **Objaw:** telefon był wcześniej sparowany z „SileliS Radio”. BT w radiu włączony i widoczny, a telefon się nie łączy. Po „Zapomnij urządzenie” i sparowaniu od nowa działa.
- **Log:** w czasie nieudanych prób ESP32 nie wypisał nic (nawet `onConnCallback: ... CONNECTING`), czyli połączenie A2DP się nie zaczęło. Po nowym parowaniu od razu CONNECTING → CONNECTED (0,05 s).
- **Przyczyna: NIEUSTALONA.** Podejrzenie: telefon ma klucz parowania, którego radio już nie ma (albo mają różne). Radio trzyma klucze w partycji `nvs` ESP32 (0x9000, 24 KB).
- **Miejsce w kodzie (ESP32) – co może skasować klucze:**
  - `ESP/NVSeeprom/NVSeeprom.cpp`, `NVS::ereaseAndInit()` (`nvs_flash_erase()` całej partycji): wołane z konstruktora przy `ESP_ERR_NVS_NO_FREE_PAGES` / `NEW_VERSION_FOUND` oraz z klawiszy `{'b', 0xa3}` (BUT2+BUT3+BUT4+EQU) w `tasksFunctions.cpp`, `keyboardQueueParameters_isEmergencyResetRequired()`;
  - biblioteka: `BluetoothA2DPCommon::init_nvs()` – to samo przy tych samych błędach;
  - wgrywanie esptool z `--erase-all`. Zwykłe wgrywanie (`program_esp_bins`: 0x1000, 0x8000, 0x10000) partycji `nvs` nie obejmuje, więc samo nie powinno kasować parowania – niesprawdzone.
  - Nie winne: `clean_last_connection()` przy BT Off kasuje tylko adres ostatniego telefonu, nie klucz.
- **Dlaczego nie poprawione:** przyczyna nieznana; obejście: zapomnieć radio w telefonie i sparować ponownie.
- **Jak sprawdzić (po kolei, bez parowania na nowo):** (1) rozłączyć i połączyć telefon; (2) BT → inne źródło → BT i połączyć; (3) wyłączyć i włączyć radio, połączyć; (4) wgrać ten sam ESP32, połączyć. Pierwszy krok, po którym się nie połączy, wskazuje winnego. Liczbę zapamiętanych telefonów daje `esp_bt_gap_get_bond_device_num()`.
- **Jak naprawić:** zależnie od wyniku. Gdy radio gubi klucz przez błąd NVS – nie kasować całej partycji bez logu; gdy klucze są różne – w obsłudze `ESP_BT_GAP_AUTH_CMPL_EVT` przy nieudanym uwierzytelnieniu usunąć stary klucz (`esp_bt_gap_remove_bond_device()`), żeby telefon mógł sparować się od nowa.

---

## MP3-3: „poprzedni” przepada, gdy zaraz po nim wyjdzie się z SD

- **Objaw:** BUT2 na pierwszym pliku katalogu i w ułamku sekundy zmiana źródła → po powrocie na SD gra ten sam utwór od tego samego miejsca, a nie poprzedni. Nic się nie zawiesza, I2S jest zwalniane normalnie.
- **Miejsce w kodzie (STM32, `STM/Src/SileliS_code/device_audioFilesPlayer.cpp`, klasa `audioFilesPlayer`):** `goToPreviousFile()`, warunek `if (stopRequest)` po `countFilesInDir()` – celowo przywraca `oldDirIdx`.
- **Przebieg:** `changeFile()` → `goToPreviousFile()` zmniejsza `dirIdx` i liczy pliki poprzedniego katalogu → wyjście z menu: `stopTasks()` → `cancelSearch(true)` przerywa liczenie → liczba plików nieznana → powrót do starego `dirIdx`, zapis punktu wznowienia.
- **Dlaczego nie poprawione:** decyzja użytkownika 2026-12-29; wystarczy nacisnąć BUT2 jeszcze raz. Bez warunku grałby zły plik (pierwszy zamiast ostatniego z poprzedniego katalogu).
- **Jak naprawić:** zapamiętać w `resumePoint_t` (`device_fatfs_enums_structs.h`), że „poprzedni” czeka, i wykonać go w `audioDecodeTask()` po powrocie. Nie usuwać `cancelSearch()`: bez niego wyjście z SD czeka na koniec szukania.
- **Jak wymusić:** gdb: `command = COMMAND_PREVIOUS_FILE`, breakpoint `fatfsMedia::countFilesInDir`, tam włożyć VOL do kolejki menu.

---

## LED-1: złe kolory diod na BT: led1 zielona, led2 czerwona, led3 czerwona (2026-12-30, 1 raz)

- **Objaw:** zgłoszenie użytkownika na BT; po jakimś czasie diody same zaświeciły dobrze. Powinno być: led1 niebieska, led2 zgaszona, led3 zielona (połączony) albo miga czerwony / zielony.
- **Miejsce:** podejrzany sprzęt, płytka `01 Hardware - developement/03b ESP32 bluetooth & HMI`: przesuwnik poziomu linii danych diod Q3 (BSS138) i **R43 = 10 kΩ** (+5 V → J6 pin 3). Program: `ESP/Leds/Leds_backlight.cpp` (`ledStripRefresh()`), `ESP/tasksFunctions/tasksFunctionsLeds.cpp` (`humanMahineDisplayLeds()`). STM32 takiego układu kolorów nie ustawia.
- **Przyczyna: niepotwierdzona.** Podejrzenie: powyżej ok. 1,8 V linię podnosi tylko R43; przy 60–100 pF dojście do 3,5 V trwa 450–760 ns (obliczone, pojemność założona), a impuls zera ma 300 ns. Zgubiony bit przesuwa kolory następnych diod. Jeden zgubiony bit nie daje jednak dokładnie tego układu kolorów.
- **Wykluczone: przerwane nadawanie przez procesor.** Cała ramka (264 bity + koniec) jest w pamięci RMT przed startem (`mem_block_symbols = 320`), przerwanie dokładania danych jest wyłączone (sprawdzone w rejestrach).
- **Zrobione w programie (2026-12-30), łagodzi skutek:** przerwa 300 µs po ramce (`LED_STRIP_RESET_TIME_US`; biblioteka daje 50 µs) i ponawianie ramki diod ciągłych co 1 s (`LED_DISPLAY_REFRESH_TIME`), więc zły kolor sam znika. Sprawdzone: ramka zepsuta w pamięci RMT po 1,3 s znowu poprawna.
- **DO ZROBIENIA (użytkownik, 2026-12-30, odłożone na później): zmienić R43 z 10 kΩ na 1 kΩ** – podprojekt `01 Hardware - developement/03b ESP32 bluetooth & HMI/`, schemat `esp32 bluetooth.kicad_sch`, płytka `esp32 bluetooth.kicad_pcb`, BOM `01 Hardware - developement/!!!BOMs/esp32 bluetooth.csv`.
- **Jak naprawić (próba na obecnej płytce):** dolutować 1–2,2 kΩ równolegle do R43, przedtem w miarę możności obejrzeć J6 pin 3 oscyloskopem. Gdy pomoże: na schemacie R43 = 1 kΩ, potem płytka i BOM; R42 zostaje 10 kΩ. Nowa wersja płytki: bufor 74AHCT1G125 zasilany z 5 V zamiast Q3 / R42 / R43.
- **Jak sprawdzić:** nie widać złych kolorów (także krótkich, do 1 s) przez kilka godzin i przy przełączaniu źródeł → usunąć wpis. Przy powtórce porównać kolory w STM32 (`ledsController`, HOTPLUG) z ramką w RMT ESP32 (0x3FF56800, bity od 192: led1, led2, led3): dobre w obu = linia danych.

---

## Obserwacja bez ustalonej przyczyny: reset STM32, 2 razy (2026-12-29, ok. 18:02 i 20:17)

- **Objaw:** STM32 sam się zresetował w trakcie testów z udawanym wyjęciem karty; mniej więcej wtedy z Windowsa zniknął też COM5 (ST-LINK).
- **Drugi raz, ok. 20:17,** w trakcie testów ręcznych: znowu jednocześnie zniknął COM5. `RCC_RSR` = 0x00400000: tylko pin NRST, bez watchdoga i bez zaniku zasilania (POR / BOR). To nie dowód, bo flaga NRST mogła zostać po wgrywaniu. Nie wiadomo, czy ktoś ruszał wtedy kabel (pytanie do użytkownika bez odpowiedzi).
- **Miejsce w kodzie:** nieznane. Podejrzenie: ST-LINK, jego kabel / port USB albo zasilanie; bez dowodu. **Użytkownik 2026-12-29: kabel micro USB słabo trzyma w gnieździe ST-LINK** – najbardziej prawdopodobna przyczyna, do potwierdzenia: nowy kabel (z liniami danych) i kilka godzin grania bez resetu → usunąć ten wpis. Gdy reset wróci na dobrym kablu: gniazdo w ST-LINK, port USB, zasilanie, program.
- **Co zrobić przy powtórce:** nie wgrywać i nie resetować; odczytać `RCC_RSR` (0x58024530, znaczenie bitów: RM0455) przez CubeProgrammer w trybie HOTPLUG, potem skasować flagi bitem RMVF (0x00010000) i zapisać 0. Sprawdzić, czy w logu COM5 przed resetem jest `assert` albo HardFault.
