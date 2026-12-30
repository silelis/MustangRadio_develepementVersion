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

## FLAC-1: niedokładne FF / FR w plikach z bardzo dużymi blokami (2026-12-30, tylko na PC)
- **Objaw:** w pliku z blokami 16384 próbek skok o 3 s myli się o kilka sekund (zmierzone do ok. 7 s po dwóch skokach). Dźwięk po skoku jest poprawny. Zwykłe pliki (bloki do 4608 próbek): 0,01–0,3 s na skok.
- **Miejsce:** `device_audioFilesPlayer_decoderStream.cpp`, `decodeFrame()` (`bytesUsed`) i `device_audioFilesPlayer.cpp`, `COMMAND_FFORWARD` / `COMMAND_FREWIND` (średnia `averageBytes / averageSamples`).
- **Prawdopodobna przyczyna (nie sprawdzona osobno):** jedna ramka ma ok. 30 KB, więc na początku pliku średnia bajtów na sekundę jest zawyżona, a skok gubi zawartość bufora.
- **Stan:** nie naprawione, takie pliki są rzadkie. Plik testowy: `ffmpeg ... -frame_size 16384 x.flac`.

## OGG-1: FF / FR w OGG przesuwa trochę za daleko (2026-12-30)
- **Objaw:** po skoku dźwięk jest dalej, niż pokazuje czas: zwykła muzyka ok. 0,5–1 s na skok, przy bardzo niskim bitrate (ok. 23 kb/s) ok. 1–3 s. FF jest przez to dłuższe niż 3 s, a FR krótsze. Dźwięk poprawny.
- **Miejsce:** `device_audioFilesPlayer_ogg.cpp`, `restartStream()` i `decodeStream()`.
- **Przyczyna:** po skoku dekoder musi czekać na początek następnej strony OGG (zwykle ok. 4 KB) i gubi stronę, którą miał w buforze; do tego zmienny bitrate.
- **Pomysł:** strony mają zapisany dokładny czas (`granulepos`), ale kodek nie może dziś poprawić `playedSamples` bez zmiany w `device_audioFilesPlayer.cpp`.
- **Dotyczy też Opus (2026-12-30):** plik mowy 12 kbit/s ląduje na PC do ok. 4 s za daleko na jeden skok, więc FR może tam nie cofać; `skala.opus` (typowy bitrate) na radiu przewija poprawnie w obie strony. Miejsce: `device_audioFilesPlayer_oggContainer.cpp`, klasa `audioFilesPlayerDecoderOggContainer` (strona OGG trwa ok. 1 s, a bufor trzyma dane na zapas). Pomysł: czytać strony samemu przez `audioFilesPlayerDecoderFile` i brać czas ze strony, jak w `device_audioFilesPlayer_m4a.cpp`.

## KODEKI-1: czego odtwarzacz nie gra i czego nie sprawdzono (2026-12-30)
Do przejrzenia z użytkownikiem zaraz po zakończeniu kodeków (`KONTEKST_MP3.md` 9.0).
- **M4A / MP4 w kawałkach (`moof`) i ucięte bez `moov`:** plik pomijany, log „M4A: no decoder or out of memory”. Miejsce: `device_audioFilesPlayer_m4aFile.cpp`, klasa `audioFilesPlayerM4aFile` (parser nie czyta `moof` ani `stz2`). Sprawdzone: `kawalki.m4a` na PC, `uciety.m4a` na PC i radiu.
- **AAC 5.1:** nie gra (na PC 0 próbek). Miejsce: `device_audioFilesPlayer_aac.cpp`, biblioteka `pvaac` obsługuje najwyżej 2 kanały.
- **HE-AAC:** wysokie tony ok. 1–2,5 dB głośniejsze niż w `ffmpeg` (do ok. 6 dB przy 18–20 kHz w `sbr_48`) – cecha biblioteki `pvaac`. Na radiu gra (obciążenie do 34 %), klawisze na takim pliku niesprawdzone.
- **HE-AAC v2 (parametryczne stereo):** niesprawdzone, brak pliku testowego.
- **Zmiana częstotliwości w środku pliku:** sprawdzona na PC (OGG, AAC); na radiu jeszcze nie (MP3, OGG, AAC).
- **MIDI:** pliki krótsze niż 4 KB po powrocie na SD grają od początku (`audioFilesPlayer::resumeFile()` wymaga 4096 B za miejscem wznowienia); plik z dwiema nutami na 200 s urywa się wcześniej (za mało bajtów na czas utworu, `device_audioFilesPlayer_midi.cpp`, `openFile()`, `MAX_PCM_SAMPLES`). W pliku MIDI typu `RIFF` / RMID dźwięku nie ma – format nierozpoznawany.
- **WavPack:** przy FF / FR krótka cisza (2–5 połówek bufora I2S po 46 ms na skok): biblioteka wczytuje cały blok i dekoduje w nim do 0,5 s dźwięku, zanim trafi w miejsce (`WavpackSeekSample64()`, wołane z `audioFilesPlayerDecoderWavpack::seekTo()`). W zwykłym graniu braków nie ma. Nie grają (plik pomijany): powyżej 96 kHz, DSD, pliki sprzed wersji 4. Tryb hybrydowy (stratny) i granie 96 kHz na radiu niesprawdzone – brak plików na karcie.
- **Musepack SV7:** wznowienie w środku bardzo długiego pliku może trwać kilka sekund: SV7 nie ma tabeli miejsc, więc `mpc_demux_seek_sample()` (`Third_Party/musepack/libmpcdec/mpc_demux.c`) przechodzi ramka po ramce od początku. Wniosek z kodu, na radiu niesprawdzony (plik testowy ma 12 s). SV8 ma tabelę.
- **TTA:** 44,1 kHz zajmuje 50 % procesora, więc pliki 88,2 / 96 kHz najpewniej będą się rwać (`get_samples()` w `Third_Party/libtta/ttadec.c`) – wyliczone, na radiu niesprawdzone (brak pliku na karcie). Pomóc może włączenie I-Cache. Nie grają: TTA2, pliki z hasłem, więcej niż 2 kanały. Skok zawsze dekoduje od początku ramki (1,04 s), stąd krótka cisza (`audioFilesPlayerDecoderTta::seekTo()`).
- **APE, wyższe poziomy kompresji:** High (3000) może się rwać, Extra High (4000) i Insane (5000) prawie na pewno – ich filtry są 4, 18 i 97 razy dłuższe niż w Normal, a Normal zajmuje już 60–68 % procesora. Na radiu niesprawdzone (na karcie są tylko pliki Normal); na PC dekodują się poprawnie. Miejsce: `filterStep()` w `Third_Party/monkeysaudio/apeDecoder.c`. Pomoże I-Cache (Normal: 68 → 49 %, próba przez debugger) i D-Cache.
- **APE, cisza po FF / FR:** dekodować można tylko od początku ramki, a ramka trwa 1,7 s (Fast–High), 6,7 s (Extra High i pliki 3.95–3.97) albo 27 s (Insane). Radio liczy po cichu od początku ramki do wskazanego miejsca; w `sh3.ape` trwa to do kilku sekund i szybko naciskane klawisze się zlewają. Miejsce: `audioFilesPlayerDecoderApe::seekTo()`. Pomysł: zapamiętywać co ok. 0,5 s stan dekodera (w Normal ok. 0,4 KB na zapis).
- **APE, czego nie gra (plik pomijany):** pliki sprzed wersji 3.95, zmiennoprzecinkowe, 32 bity, więcej niż 2 kanały. Sumy kontrolne ramek nie są sprawdzane, więc uszkodzona ramka może dać szum. Sztuczny plik z samą ciszą (190 B na 12 s) kończy się za wcześnie: odtwarzacz potrzebuje co najmniej 1 bajtu na każde wywołanie dekodera (`audioFilesPlayerDecoderTimeline::decodeFrame()`).
- **Funkcje `inline` w bibliotekach (rozstrzygnięte):** projekt kompiluje się z `-O0`, więc GCC ich nie wstawia mimo `#pragma GCC optimize ("O2")`. Wymuszenie (`always_inline`) mają APE (107 → ok. 70 %), TTA (52 → 50 %), AAC, ALAC, Tremor i Opus. W MIDI, WavPack, Musepack i Speex sprawdzone na radiu: nie pomaga albo pogarsza (MIDI 33 → 40 %, WavPack 35 → 39 %, Speex 26 → 29 %), więc tam go nie ma.
- **Testy uszkodzonych plików na PC:** kilka procent popsutych plików blokuje i usuwa prawdopodobnie Bitdefender (kod 2 programu testowego) – to nie błąd dekodera.

## LED-1: złe kolory diod na BT: led1 zielona, led2 czerwona, led3 czerwona (2026-12-30, 1 raz)

- **Objaw:** zgłoszenie użytkownika na BT; po jakimś czasie diody same zaświeciły dobrze. Powinno być: led1 niebieska, led2 zgaszona, led3 zielona (połączony) albo miga czerwony / zielony.
- **Miejsce:** podejrzany sprzęt, płytka `01 Hardware - developement/03b ESP32 bluetooth & HMI/`: **na płytce użytkownika nie ma Q3 (BSS138), R42 ani R43; GPIO16 ESP32 jest połączony wprost z DIN diod** (użytkownik 2026-12-30). Program: `ESP/Leds/Leds_backlight.cpp` (`ledStripRefresh()`), `ESP/tasksFunctions/tasksFunctionsLeds.cpp` (`humanMahineDisplayLeds()`). STM32 takiego układu kolorów nie ustawia.
- **Przyczyna: bardzo prawdopodobna, niepotwierdzona pomiarem – za niski poziom sygnału.** Karta WS2812B (Worldsemi): jedynka na DIN od 0,7 × VDD, czyli 3,5 V przy 5 V; ESP32 daje najwyżej ok. 3,3 V (gwarantowane tylko 0,8 × 3,3 V ≈ 2,64 V – z kopii danych, nie z oryginału Espressif). Działa bez zapasu, więc zakłócenie albo spadek napięcia przekłamuje bity. Karty dokładnie tej odmiany (WS2812B-B) nie udało się pobrać, jej próg może być inny. **Druga możliwa przyczyna – czasy impulsów (sprostowanie 2026-12-30):** ustawienie biblioteki `LED_MODEL_WS2812` ma niski stan jedynki 0,3 µs; pasuje do starszej karty WS2812B (0,30–0,60), ale nie do WS2812B-V5 (0,58–1,0 µs; próg jedynki V5: 2,7 V albo 0,63 × VDD, zależnie od karty). Wersja diod użytkownika nieznana. Rodzaj diod wybiera się w `chip_config_ESP32_WROOM32D_DEVBOARD.h` (`LED_TYPE_...`, domyślnie `LED_TYPE_WS2812B` = jak dotąd); gdy złe kolory wrócą, wypróbować `LED_TYPE_WS2812B_V5` (0,6 / 0,6 µs).
- **Wykluczone: przerwane nadawanie przez procesor.** Cała ramka (264 bity + koniec) jest w pamięci RMT przed startem (`mem_block_symbols = 320`), przerwanie dokładania danych jest wyłączone (sprawdzone w rejestrach).
- **Zrobione w programie (2026-12-30), łagodzi skutek:** przerwa 300 µs po ramce (`LED_STRIP_RESET_TIME_US`; biblioteka daje 50 µs) i ponawianie ramki diod ciągłych co 1 s (`LED_DISPLAY_REFRESH_TIME`), więc zły kolor sam znika. Sprawdzone: ramka zepsuta w pamięci RMT po 1,3 s znowu poprawna.
- **DO ZROBIENIA (użytkownik, zaraz po testach ręcznych radia):** zdjąć zworkę i wlutować Q3 = BSS138, R42 = 10 kΩ, **R43 = 1 kΩ** (nie 10 kΩ: zbocze byłoby za wolne) – schemat `esp32 bluetooth.kicad_sch` w `01 Hardware - developement/03b ESP32 bluetooth & HMI/`, płytka, BOM `01 Hardware - developement/!!!BOMs/esp32 bluetooth.csv`. Albo bufor 74AHCT1G125 zasilany z 5 V. **UWAGA: przy zworce GPIO16 → diody NIE wlutowywać R43** – podałby +5 V na pin ESP32.
- **Szybka próba bez przeróbki:** dioda prostownicza 1 A (1N4007) w szereg z +5 V diod (J6 pin 1), paskiem w stronę diod LED; mogą świecić trochę słabiej: VDD spada do ok. 4,2 V, próg do ok. 2,9 V. Gdy złe kolory znikną, przyczyna potwierdzona.
- **Źródła:** WS2812B https://cdn-shop.adafruit.com/datasheets/WS2812B.pdf ; ESP32 https://docs.deneyapkart.org/en/Cards/Deneyap-Kart/Electrical-Specifications-esp32.md
- **Jak sprawdzić:** nie widać złych kolorów (także krótkich, do 1 s) przez kilka godzin i przy przełączaniu źródeł → usunąć wpis. Przy powtórce porównać kolory w STM32 (`ledsController`, HOTPLUG) z ramką w RMT ESP32 (0x3FF56800, bity od 192: led1, led2, led3): dobre w obu = linia danych.

---

## Obserwacja bez ustalonej przyczyny: reset STM32, 2 razy (2026-12-29, ok. 18:02 i 20:17)

- **Objaw:** STM32 sam się zresetował w trakcie testów z udawanym wyjęciem karty; mniej więcej wtedy z Windowsa zniknął też COM5 (ST-LINK).
- **Drugi raz, ok. 20:17,** w trakcie testów ręcznych: znowu jednocześnie zniknął COM5. `RCC_RSR` = 0x00400000: tylko pin NRST, bez watchdoga i bez zaniku zasilania (POR / BOR). To nie dowód, bo flaga NRST mogła zostać po wgrywaniu. Nie wiadomo, czy ktoś ruszał wtedy kabel (pytanie do użytkownika bez odpowiedzi).
- **Miejsce w kodzie:** nieznane. Podejrzenie: ST-LINK, jego kabel / port USB albo zasilanie; bez dowodu. **Użytkownik 2026-12-29: kabel micro USB słabo trzyma w gnieździe ST-LINK** – najbardziej prawdopodobna przyczyna, do potwierdzenia: nowy kabel (z liniami danych) i kilka godzin grania bez resetu → usunąć ten wpis. Gdy reset wróci na dobrym kablu: gniazdo w ST-LINK, port USB, zasilanie, program.
- **Co zrobić przy powtórce:** nie wgrywać i nie resetować; odczytać `RCC_RSR` (0x58024530, znaczenie bitów: RM0455) przez CubeProgrammer w trybie HOTPLUG, potem skasować flagi bitem RMVF (0x00010000) i zapisać 0. Sprawdzić, czy w logu COM5 przed resetem jest `assert` albo HardFault.
