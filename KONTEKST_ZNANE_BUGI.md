# KONTEKST: Mustang Radio – ZNANE BUGI

> **Dla Claude:** lista znanych, świadomie niepoprawionych błędów (objaw, przyczyna, dlaczego nie poprawione, możliwe rozwiązanie). Zasady pracy: `KONTEKST_I2C.md`, sekcja 0. Przy poprawieniu błędu – przenieść wpis do historii gita (usunąć stąd).
> **Każdy wpis musi mieć** (wymaganie użytkownika 2026-12-29): objaw; **miejsce w kodzie** – układ (STM32 / ESP32), pełna ścieżka pliku, klasa i metoda, konkretny warunek / zmienna; przebieg krok po kroku; przyczynę; dlaczego nie poprawione; **jak naprawić** (co i w której metodzie zmienić); jak wymusić i sprawdzić. Szukać po nazwach metod i warunkach, nie po numerach linii (przesuwają się).
> Skróty ścieżek: **STM** = `02_Firmware/02_STM32/Radio_main/Core/`, **ESP** = `02_Firmware/01_ESP32/HMI_and_bluetooth/main/`.
> Stan na **2027-01-01**. Porządki 2027-01-01: usunięte rzeczy poprawione i nieaktualne (poprzednia wersja: `git show bf45bb95:KONTEKST_ZNANE_BUGI.md`).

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

## MP3-4: po dłuższym zatrzymaniu procesora dźwięk rwie się do zmiany pliku (2027-01-01)

- **Objaw:** ok. 10,8 braków na sekundę (co druga połowa bufora I2S to cisza), mimo małego obciążenia. Samo nie mija (obserwowane ok. 7 s i przez 7 kolejnych plików). Później znikło bez resetu; nie ustalono, co je usunęło.
- **Kiedy:** po zatrzymaniu STM32 przez gdb na czas, w którym kołowe DMA gra dalej. Bez cache 2 próby z 3, z I + D-Cache 1 z 1. Cache nie jest przyczyną. W zwykłej pracy nie widziane (60 min, 0 braków).
- **Miejsce (STM32, prawdopodobne):** `STM/Src/SileliS_code/CircularBuffer_threadSafe.cpp`, `switchHalfFromISR()`, `commitWrite()` (`skipped`): po zaległych przerwaniach „połowa” i „koniec” zapis i DMA się rozjeżdżają. Dokładny przebieg nieustalony.
- **Dlaczego nie poprawione:** znalezione przy pomiarze cache; to kod wspólny, zmiana wymaga zgody użytkownika.
- **Jak naprawić (pomysł, niesprawdzony):** po kilku brakach z rzędu przy gotowym dekoderze zatrzymać DMA, `reset()`, zapełnić obie połowy i wystartować od nowa.
- **Jak wymusić:** `braki_halt.py` (narzędzia testowe), kilka razy. Pomiary braków po użyciu gdb powtórzyć, zanim się im uwierzy.

---

## KODEKI-1: czego odtwarzacz nie gra i czego nie sprawdzono (2026-12-30)
Do przejrzenia z użytkownikiem (`KONTEKST_MP3.md` 9.0). Obciążenie zwykłych plików: tabela w `README.md`.

### Podsumowanie z oceną (2026-12-30)
Poważność: **W** = wysoka (radio się zawiesza albo zwykłe pliki nie grają), **Ś** = średnia (słychać albo przeszkadza w obsłudze), **N** = niska (rzadkie pliki, prawie niesłyszalne). **Klasy W dziś nie ma.** Trudność naprawy to ocena z kodu, nie próba. Szczegóły i miejsca w kodzie: lista niżej.

| Nr | Co | Poważność | Naprawa |
|---|---|---|---|
| K1 | ALAC: 31–45 % procesora, wynik waha się między próbami tego samego pliku (raz 22 %); braków 0. Przeniesienie plików nic nie zmieniło: 45 % było też przed nim | N | nic nie trzeba; przyczyna wahań nieustalona |
| K2 | APE: cisza po FF / FR. **Cofanie poprawione 2026-12-31** (zapis stanu dekodera co 0,1–0,3 s z ostatnich 16 s): po zwykłym słuchaniu 2 braki na skok (ok. 0,1 s) w High. Zostaje FF i cofanie w miejsce przeskoczone: do ok. 1 s, w plikach o długich ramkach kilka sekund | N | w przód nie da się: trzeba liczyć od początku ramki; cache skróci |
| K3 | APE Insane (5000): 211 % procesora z oboma cache, rwie się. Niższe poziomy grają (Extra High 54 %, High 28 %; próba 2026-12-31 z tym samym ustawieniem cache) | Ś | **ograniczenie sprzętu (szybkość procesora), nie będzie naprawiane.** Decyzja użytkownika 2027-01-01: pomijać plik jak uszkodzony, z osobnym logiem `HW_LIMITATION_ERROR`; ta sama kategoria dla plików, na które brakuje RAM (K16, K21). Zrobione i sprawdzone na radiu 2027-01-01: log `HW_LIMITATION_ERROR (CPU too slow) APE`, gra następny plik |
| K6 | Brak plików do sprawdzenia: długi Musepack SV7, sklejony Opus o zmiennej częstotliwości, NSF z układami innymi niż FDS, SID z 3 układami | N | test na radiu, gdy będą pliki |
| K7 | OGG, Opus, Speex, WavPack, TTA: krótka cisza po skoku (ok. 0,1–0,5 s; TTA niezmierzone) | N | nie warto: dekoder musi się rozpędzić |
| K8 | Opus 510 kbit/s: 2 braki na samym początku pliku (`max_510k.opus`) | N | nie jest mała (sprawdzone w kodzie 2026-12-31): DMA rusza dopiero przy obu pełnych połowach `i2sBuffer`, więc więcej zapasu = większy bufor (RAM) w `device_audioFilesPlayer.h`. Dla 2 braków nie warto |
| K9 | HE-AAC: wysokie tony o ok. 1–2,5 dB głośniejsze niż w `ffmpeg` | N | trudna: wewnątrz biblioteki `pvaac` |
| K10 | Wznawianie krótkich plików poprawione 2026-12-31 (`resumeFile()`: za miejscem wznowienia wystarczy 1/8 małego pliku), sprawdzone na radiu na `venture.mid`. Zostaje: MIDI z kilkoma nutami na długi czas = plik urywa się za wcześnie; to samo robi sztuczny APE z samą ciszą | N | średnia: odtwarzacz liczy postęp w bajtach pliku, trzeba by zmienić jego zasadę |
| K12 | WMA po wyjęciu karty: cisza od razu (poniżej 1 s), ale piny I2S w high-Z dopiero po 3–6 s (inne formaty 0,4–2,5 s) | N | nie warto; prawdopodobnie dekoder kilka razy z rzędu próbuje czytać i czeka na błąd karty |
| K13 | WMA: krótka cisza po FF / FR, ok. 1–2 braki na skok (14–18 po 15 skokach) w plikach 44,1 kHz; przy 8 kHz brak | N | nie warto; cache pewnie skróci (niezmierzone) |
| K14 | Długi M4A / MP4 w kawałkach (1 h, 3600 kawałków): rusza po ok. 4 s, w tym czasie klawisze i wyjście z SD czekają | N | średnia: czytać nagłówki kawałków w trakcie grania, nie wszystkie przy otwarciu |
| K16 | MOD / XM / S3M / IT: moduł po rozpakowaniu zajmuje 1,5–4 razy więcej RAM niż plik, bo biblioteka trzyma każdą nutę w 8 B, a próbki bez kompresji. Nie mieści się np. `river boat.it` (512 KB → 1,4 MB), `alien incident…s3m` (293 KB → 1,1 MB). Plik jest pomijany z logiem `HW_LIMITATION_ERROR (not enough RAM) MOD` | N | **nie będzie naprawiane – ograniczenie sprzętu (RAM)** (użytkownik 2026-12-31). To obsługa błędu, nie usterka: za duży plik jest pomijany i rusza następny |
| K17 | MOD / XM / S3M / IT: krótka cisza po FF / FR, zwykle 0,1–0,2 s (0–4 braki), przy dużych modułach do 0,35 s | N | **nie będzie naprawiane – ograniczenie sprzętu (szybkość procesora)**, zaakceptowane dla kodeków retro (użytkownik 2026-12-31). Biblioteka skacze tylko na początek wzoru, dalej nuty trzeba przejść (już bez miksowania) |
| K19 | SID: cisza po FF ok. 1,1–1,6 s, po FR do ok. 1 s: program C64 trzeba wykonać od najbliższego zapisu stanu (co 5 s) do nowego miejsca | N | ograniczenie sprzętu (szybkość procesora); czasy sprzed włączenia cache, zmierzyć ponownie |
| K20 | SID: plik poniżej ok. 1 KB kończy się przed 3 minutami (każde wywołanie dekodera musi oddać 1 bajt pliku); prawdziwe pliki są większe | N | nie warto |
| K21 | Gry: plik niemieszczący się w RAM jest pomijany (np. VGM 656 KB po rozpakowaniu potrzebuje ok. 860 KB) | N | ograniczenie sprzętu, jak K16; log `HW_LIMITATION_ERROR (not enough RAM) GME` |
| K22 | Gry: cisza po skoku. SPC do ok. 2 s, NSF i GBS 0,3–0,7 s, VGM z YM2612 FF bez ciszy, FR do ok. 1,7 s: jak K19, emulator musi dojść do nowego miejsca | N | ograniczenie sprzętu; czasy sprzed włączenia cache, zmierzyć ponownie |
| K15 | HE-AAC v2: miejscami inna faza prawego kanału niż w `ffmpeg` (mniej przestrzenny dźwięk, bez trzasków) | N | nie warto: `pvaac` nie obsługuje opcjonalnych parametrów IPD / OPD |

**Nieobsługiwane pliki** (pomijane, radio gra dalej; poważność N):

| Co | Dodanie |
|---|---|
| AAC 5.1 | trudne: inna biblioteka |
| WavPack powyżej 96 kHz | średnie: zmniejszanie częstotliwości, dużo pracy procesora |
| WavPack DSD, TTA2, TTA z hasłem, APE sprzed 3.95, APE 32 bity i float | nie warto, bardzo rzadkie |
| M4A ucięte (bez `moov`) | niemożliwe: w pliku nie ma tabeli miejsc |
| WMA Pro, Lossless, Voice | średnie: następne pliki FFmpeg (LGPL); mało plików |
| WMA z DRM | niemożliwe: plik zaszyfrowany |

FLAC, OGG, Opus i WavPack z więcej niż 2 kanałami grają, ale słychać tylko dwa (dodanie miksu na stereo: łatwe do średniego).

**Brakujące funkcje odtwarzacza (nie błędy):** granie z USB, tytuł i wykonawca na wyświetlaczu, listy odtwarzania, wznowienie po wyłączeniu radia (NVS).

**Proponowana kolejność:** decyzja o APE Insane (K3), reszta tylko, gdy będzie przeszkadzać.

### Szczegóły
- **Nie cofać w `audioFilesPlayer::decodeFile()`:** `isMediaReady()` jest sprawdzane przed każdą ramką. Mały plik jest cały w `fileBuffer`, więc po wyjęciu karty błędu odczytu nie będzie i muzyka grałaby do końca.
- **M4A / MP4 w kawałkach (`moof`):** gra (`audioFilesPlayerM4aFile::openFragments()`), skoki do ok. 75 ms. Przy otwarciu czyta nagłówki wszystkich kawałków (K14). Czas ramki bierze z drugiej ramki pliku; gdy czasy ramek są różne, skok może trafić obok.
- **M4A / MP4 ucięte bez `moov`, tabela `stz2`:** plik pomijany, log „M4A: no decoder or bad file”. Sprawdzone: `uciety.m4a` na PC i radiu.
- **AAC 5.1:** nie gra (na PC 0 próbek). Miejsce: `device_audioFilesPlayer_aac.cpp`, biblioteka `pvaac` obsługuje najwyżej 2 kanały.
- **HE-AAC:** wysokie tony ok. 1–2,5 dB głośniejsze niż w `ffmpeg` (do ok. 6 dB przy 18–20 kHz w `sbr_48`) – cecha biblioteki `pvaac`. Na radiu gra (obciążenie do 37 %); FF, FR, pauza, następny / poprzedni na pliku `.aac` sprawdzone 2026-12-30.
- **HE-AAC v2 (parametryczne stereo):** na PC gra (2 pliki, zgodność z `ffmpeg` 0,999 w pliku `al_sbr_ps_06_new.mp4`, skoki do 56 ms, ok. 650 uszkodzonych plików bez błędu pamięci). **Testować tylko 32-bitowym programem (`pc\b32.sh`, `HOST=.../host32.exe`):** `ps_allocate_decoder.cpp` w `pvaac` zakłada wskaźniki 4-bajtowe, więc 64-bitowy `host.exe` się wywala; na STM32 (32 bity) tego błędu nie ma. Różnica wobec `ffmpeg` w `al_sbr_ps_04_new.mp4` (wyjaśniona 2026-12-31): przez ok. 1 s, w paśmie 0,5–2 kHz, prawy kanał ma inną fazę przy tej samej głośności; reszta pliku różni się najwyżej o pojedyncze jednostki. To pasuje do opcjonalnych parametrów IPD / OPD, których nie ma w kodzie `pvaac` (K15). Na radiu gra bez braków (14–18 %).
- **MIDI:** w ostatniej 1/8 krótkiego pliku wznowienie zaczyna od początku (`audioFilesPlayer::resumeFile()`); plik z dwiema nutami na 200 s urywa się wcześniej (za mało bajtów na czas utworu, `device_audioFilesPlayer_midi.cpp`, `openFile()`, `MAX_PCM_SAMPLES`).
- **WavPack:** przy FF / FR krótka cisza (2–5 połówek bufora I2S po 46 ms na skok): biblioteka wczytuje cały blok i dekoduje w nim do 0,5 s dźwięku, zanim trafi w miejsce (`WavpackSeekSample64()`, wołane z `audioFilesPlayerDecoderWavpack::seekTo()`). W zwykłym graniu braków nie ma. Nie grają (plik pomijany): powyżej 96 kHz, DSD, pliki sprzed wersji 4. 96 kHz / 24 bit gra na radiu (63 %). Tryb stratny: zgodny z `ffmpeg` do ±1, na radiu 38–44 %.
- **Musepack SV7:** wznowienie w środku bardzo długiego pliku może trwać kilka sekund: SV7 nie ma tabeli miejsc, więc `mpc_demux_seek_sample()` (`Third_Party/musepack/libmpcdec/mpc_demux.c`) przechodzi ramka po ramce od początku. Wniosek z kodu, na radiu niesprawdzony (plik testowy ma 12 s). SV8 ma tabelę.
- **TTA:** nie grają: TTA2, pliki z hasłem, więcej niż 2 kanały. Skok zawsze dekoduje od początku ramki (1,04 s), stąd krótka cisza (`audioFilesPlayerDecoderTta::seekTo()`).
- **APE Insane:** filtry 97 razy dłuższe niż w Normal, `filterStep()` w `Third_Party/monkeysaudio/apeDecoder.c`; na PC dekoduje się poprawnie. **DECYZJA UŻYTKOWNIKA do podjęcia:** zostawić; pomijać z logiem tylko Insane (propozycja Claude); usunąć APE (katalog `monkeysaudio`, 7 KB).
- **APE, cisza po FF / FR:** dekodować można tylko od początku ramki, a ramka trwa 1,7 s (Fast–High), 6,7 s (Extra High i pliki 3.95–3.97) albo 27 s (Insane). Radio liczy po cichu od początku ramki do wskazanego miejsca; w `sh3.ape` trwa to do kilku sekund i szybko naciskane klawisze się zlewają. Miejsce: `audioFilesPlayerDecoderApe::seekTo()`. Od 2026-12-31 dekoder zapamiętuje stan (`saveState()`, `loadState()`, do 64 KB sterty), więc cofanie w miejsce niedawno grane jest szybkie.
- **APE, czego nie gra (plik pomijany):** pliki sprzed wersji 3.95, zmiennoprzecinkowe, 32 bity, więcej niż 2 kanały. Uszkodzona ramka (dawne K11, poprawione 2026-12-31): próbka spoza zakresu pliku = reszta ramki pominięta; w próbach szum 0–4 ms (było do 14 ms). Suma kontrolna ramki nic by nie dała: znana jest dopiero, gdy cała ramka już zagrała. Sztuczny plik z samą ciszą (190 B na 12 s) kończy się za wcześnie: odtwarzacz potrzebuje co najmniej 1 bajtu na każde wywołanie dekodera (`audioFilesPlayerDecoderTimeline::decodeFrame()`).
- **WMA (2026-12-31):** miejsce po skoku zależy od czasów zapisanych w pliku. Zwykle błąd do 25 ms, ale w jednym pliku `.asf` z archiwum FFmpeg (`saltnpepa-doyouwantme.asf`) do 0,4 s, bo czasy w nim są niedokładne; słychać tylko inne miejsce skoku. `audioFilesPlayerDecoderWma::seekTo()`. Poważność N, nie warto poprawiać.
- **Funkcje `inline` w bibliotekach (rozstrzygnięte):** projekt kompiluje się z `-O0`, więc GCC ich nie wstawia mimo `#pragma GCC optimize ("O2")`. Wymuszenie (`always_inline`) mają APE (107 → ok. 70 %), TTA (52 → 50 %), AAC, ALAC, Tremor i Opus. W MIDI, WavPack, Musepack i Speex sprawdzone na radiu: nie pomaga albo pogarsza (MIDI 33 → 40 %, WavPack 35 → 39 %, Speex 26 → 29 %), więc tam go nie ma.
- **Testy uszkodzonych plików na PC:** kilka procent popsutych plików blokuje i usuwa prawdopodobnie Bitdefender (kod 2 programu testowego) – to nie błąd dekodera.

## PWR-1: po power off / on z wpiętym COM radio nie zaczyna od początku (2026-12-31)

- **Objaw:** COM10 zasila oba układy, więc power off wyłącza tylko przekaźnik (5 V i 12 V). ESP32 działa dalej i co 1 s wysyła ostatnie kolory (`humanMahineDisplayLeds()`), pamięta też kalibrację silnika. STM32 po 2 s robi tylko `Init` bieżącego źródła (`device_powerOff.cpp`, koniec `radioPowerOff()`). Pierwsze naciśnięcie Power zmienia wtedy źródło, a nie włącza radia.
- **Dlaczego nie poprawione:** w aucie nie ma COM i oba układy startują od zera (użytkownik 2026-12-31: raczej nie obsługiwać). Obejście: zresetować oba układy (`reset_oba.py`).
- **Skutek uboczny dla diod:** ESP32 podaje napięcie na DIN niezasilonych diod, więc mogą źle wystartować (podejrzenie, LED-1). Bufor na płytce LED final to odcina.
- **Jak naprawić, gdyby było trzeba:** a) oba układy restartują się przy power off (wymaga zmiany decyzji 2026-12-07 „bez resetów MCU”, `KONTEKST_I2C.md`); b) ESP32 przy power off gasi diody i trzyma GPIO16 w zerze, a po włączeniu wysyła kolory od nowa (trzeba ustalić, po czym pozna power on).

## LED-1: złe kolory diod albo diody zamarłe (2026-12-30 i 31)

- **Objaw:** złe kolory na BT (led1 zielona, led2 i led3 czerwone), same wróciły do dobrych. 2026-12-31 ok. 18:36, po power off / on z wpiętym COM, diody zamarły na starym obrazie i nie przyjmowały nowych kolorów. **2027-01-01 po resetach ESP32 diody znowu przyjmują kolory;** nie wiadomo, kiedy i dlaczego puściły.
- **Miejsce: sprzęt za ESP32.** W czasie zamarcia ramki w RMT były dobre (16 z 16), a GPIO16 się przełączało. Podejrzane: zworka GPIO16 → DIN, złącze (dane, masa), pierwsza dioda paska. Na płytce użytkownika nie ma Q3, R42 ani R43: GPIO16 idzie wprost na DIN.
- **Wykluczone pomiarami (nie powtarzać):** program STM32 i ESP32 (6 źródeł, korektor, utrata łącza, ok. 490 odczytów ramki i 494 losowe ramki bez błędu), przerwane nadawanie (cała ramka jest w pamięci RMT), czasy impulsów (próg diod ok. 0,49 µs, program 0,3 / 0,9 µs: zapas 0,19 i 0,4 µs; `LED_TYPE_WS2812B_V5` zmniejszyłby go do 0,1 µs), przerwa między ramkami (wystarcza 50 µs, jest 300 µs), najsłabsze wyjście GPIO16.
- **Łagodzi skutek (w programie):** `LED_STRIP_RESET_TIME_US` 300 µs i ponawianie ramki co 1 s (`LED_DISPLAY_REFRESH_TIME`): pojedynczy zły kolor sam znika.
- **DECYZJA 2027-01-01: bufor 74AHCT1G125W5-7 na płytce LED** (`01 Hardware - final/03 LED_display`, narysowany, DRC bez zwarć i przerw, schemat zgodny z płytką; płytka niezamówiona). J1.3 → R13 22 Ω → pin 2 (R5 10 kΩ do GND) → pin 4 → DIN D4; pin 1 (OE) i 3 = GND, pin 5 = +5 V. Układ musi być AHCT (próg 2,0 V), nie AHC (ok. 3,5 V). Bufor nie naprawi przerwy na styku.
  - **Płytka HMI:** Q3, R42, R43 niewlutowane (na schemacie DNP), GPIO16 zwarte z J6.3; zworki nie ma na samej płytce. Propozycja do wersji final: w jej miejsce 68 Ω. **R43 przy zwarciu podałby +5 V na pin ESP32.**
  - **UWAGA, kable:** w final J1 i J3 mają 1 = +5 V, 2 = GND, 3 = dane (jak J6 w HMI, kabel 1:1); w developement J1 ma 1 = GND, 2 = +5 V. Starego kabla do nowej płytki nie podłączać.
  - **Po podłączeniu płytki final zmienić program ESP32:** w `chip_config_ESP32_WROOM32D_DEVBOARD.h` ustawić `LED_AUDIO_SOURCE_POSITION_IN_WIRE` 1, `LED_PERIPHERY_SOURCE_POSITION_IN_WIRE` 2, `LED_ERROR_POSITION_IN_WIRE` 3 (pozycje od 1; dziś 9, 10, 11). Oba układy sprawdzone w pamięci i w ramce RMT (`ledpozycje.py`), na prawdziwej płytce final jeszcze nie.
- **DO ZROBIENIA (użytkownik):** sprawdzić zworkę GPIO16 → DIN, złącze paska (dane i masa) i luty pierwszej diody. Gdy diody znowu zamarną: nie wyłączać radia, dociskać te miejsca po kolei plastikiem i patrzeć, przy którym kolory wrócą. Nie zewrzeć +5 V z linią danych.
- **Przy powtórce (Claude):** porównać `ledsController` w STM32 z ramką w RMT ESP32 (0x3FF56800): dobre w obu = sprzęt. Narzędzia w `D:\MustangRadio_narzedzia_testowe_2026-12-30\`: `espocd.sh` (najpierw), `ledczyt.py`, `ledcam.py`, `ledstm.py`, `ledszybko.py`, `ledpozycje.py`. Po wgraniu innego programu ESP32 adresy w skryptach (`pLedDisplay`, `LOC`) wziąć z ELF od nowa; od 2027-01-01 uchwyt taśmy jest w obiekcie pod +20 (było +16). `leddlugo.py` (ok. 16 ramek/s przez J-Link) zrestartował raz ESP32. Nie zostawiać ESP32 zatrzymanego: po 5 s spada łącze. Kamera: jedno zdjęcie po każdym ustawieniu, przy jasności 2–16 (przy 128 środek diody jest biały).
- **Usunąć wpis,** gdy przez kilka godzin i przy przełączaniu źródeł (na płytce z buforem) nie będzie złych kolorów.

---

## Obserwacja bez ustalonej przyczyny: reset STM32, 2 razy (2026-12-29, ok. 18:02 i 20:17)

- **Objaw:** STM32 sam się zresetował w trakcie testów z udawanym wyjęciem karty; mniej więcej wtedy z Windowsa zniknął też COM5 (ST-LINK).
- **Drugi raz, ok. 20:17,** w trakcie testów ręcznych: znowu jednocześnie zniknął COM5. `RCC_RSR` = 0x00400000: tylko pin NRST, bez watchdoga i bez zaniku zasilania (POR / BOR). To nie dowód, bo flaga NRST mogła zostać po wgrywaniu. Nie wiadomo, czy ktoś ruszał wtedy kabel (pytanie do użytkownika bez odpowiedzi).
- **Miejsce w kodzie:** nieznane. Podejrzenie: ST-LINK, jego kabel / port USB albo zasilanie; bez dowodu. **Użytkownik 2026-12-29: kabel micro USB słabo trzyma w gnieździe ST-LINK** – najbardziej prawdopodobna przyczyna, do potwierdzenia: nowy kabel (z liniami danych) i kilka godzin grania bez resetu → usunąć ten wpis. Gdy reset wróci na dobrym kablu: gniazdo w ST-LINK, port USB, zasilanie, program.
- **Co zrobić przy powtórce:** nie wgrywać i nie resetować; odczytać `RCC_RSR` (0x58024530, znaczenie bitów: RM0455) przez CubeProgrammer w trybie HOTPLUG, potem skasować flagi bitem RMVF (0x00010000) i zapisać 0. Sprawdzić, czy w logu COM5 przed resetem jest `assert` albo HardFault.

## AUDYT 2027-01-01: co zostało
Błędy znalezione przez agentów poprawione i sprawdzone 2027-01-01 (w kodzie komentarz z numerem: A1, A2, A4–A7, B1–B4, B6–B9, C1, C2, C4–C9, C11, X1, Y1, Y4, D1, D3–D6). Poprzednia pełna lista: `git show 149dc73f:KONTEKST_ZNANE_BUGI.md`. Zasada użytkownika: poprawki **tylko w naszych plikach**, nie w plikach ST, Espressif ani bibliotek.

**Testy przez wstrzykiwanie z debuggera na radiu (2027-01-01), zaliczone:**
- **A1** (udawany nośnik: sektor 512 przyjęty, 1024 / 2048 / 4096 odrzucone), **A4** (błąd pinów I2S), **C8** (brak RAM przy BT On; następne On działa), **C6** (brak RAM: ESP32 – odbiór, SYSTEM, diody, log, ramka BT, klawisz; STM32 – log, SYSTEM, diody, ramka BT), **B9b** (zmiana nośnika w trakcie czekania na blokadę).
- **B1**: 117 przerwań klawiszy przy wyłączonym cache flash w czasie BT On, bez restartu.
- **C5 / Y1** (OGG: 2 uszkodzone nagłówki tabel, brak RAM na tabele), **X1** (MPC SV8: za duża tabela i uszkodzone dane), **A2** (MIDI: brak RAM przy przydziale 1, 2, 3, 5, 9–13 z 13; pozostałe tylko na PC): plik pominięty, następny gra, 0 B wycieku.
- **C7** (Release: pełna kolejka menu, ESP32 w resecie): po 30 s DOWN polecenie wyłączenia ponawiane co ok. 1,7 s, po zwolnieniu menu zwykłe wyłączenie.

**Nadal niesprawdzone:** B1 – ręcznie parowanie telefonu przy kręceniu gałkami; A1 – prawdziwy pendrive (po lutowaniu USB); A5 (`NVS::get_str()` / `get_blob()`) – funkcji nikt nie woła, linker je usuwa; C6 – ramka silnika w STM32 (wysyłana tylko przy kalibracji). C13 – sprawdzone w kodzie: zostaje celowy `assert` przy nieudanym Init BT / SD (decyzja przed Release).

**Obserwacje:**
- Po teście wyłączania (przekaźnik puszczony, zasilanie tylko z kabli USB) STM32 restartował się co ok. 0,6 s; RSR = 0x01E80000 (BOR / POR). Prawdopodobnie za słabe zasilanie z USB – niepotwierdzone po włączeniu POWER.
- Raz po włączeniu radia odtwarzanie stało na ok. 66 s utworu (MP3, ramka 2533), bez logów; przyczyna nieznana (może pauza), po resecie gra.

### Drugi audyt (2027-01-01): 3 agentów, każde zgłoszenie sprawdzone przez osobnego agenta
Wszystko tylko z kodu, nic nie odtworzone na radiu, **nic jeszcze niepoprawione**. Nowych błędów w poprawkach z `44320584` nie znaleziono. STM32: pliki w `Radio_main/Core/Src/SileliS_code/`, ESP32: w `main/`.

| Nr | Gdzie | Błąd i skutek | Werdykt | Waga |
|---|---|---|---|---|
| N1 | ESP32 `keyboard.cpp:400` | `ESP_ERROR_CHECK(gptimer_stop())` w przerwaniu timera (co 50 µs). Przerwanie spóźnione o ponad 50 µs → drugi alarm → błąd → restart ESP32 | potwierdzony (niepewne tylko, czy sprzęt zatrzymuje oczekujący alarm) | wysoka, rzadki |
| N2 | STM32 `device_fatfs.cpp:641`, skan `:400`, `:445` | `FR_INT_ERR` (uszkodzony łańcuch klastrów jednego pliku lub katalogu) traktowany jak błąd karty → granie z całej karty staje do jej wyjęcia | potwierdzony | średnia |
| N3 | STM32 `menu_radioMenu.cpp:423` | Łącze wraca, gdy użytkownik jest w korektorze → audio w tle bez ReturnInit → BT wyłączony do wyjścia z korektora (12–14 s, dłużej przy kręceniu). Tylko gdy ESP32 sam był DOWN albo się zrestartował. SD: tylko odtwarzacz czekający na łącze | potwierdzony | niska / średnia |
| N4 | ESP32 `keyboard.cpp:76, 116, 153` | Klawisz naciśnięty w czasie obsługi gałki (do 65 ms po ruchu) przepada; dwa piny naraz psują stan obsługi | częściowo (przyczyna inna niż w zgłoszeniu) | średnia / niska |
| N5 | STM32 `ogg/…_ogg.cpp`, `startCodec()` | Liczba kanałów z pliku (do 255), biblioteka nie sprawdza `calloc` (init i pierwszy pakiet) → brak RAM dla radia, zapis pod adres 0 | potwierdzony | niska / średnia |
| N6 | STM32 `ogg/…_oggContainer.cpp:63`, `openFile()` | Nagłówki ze złą sumą za ostatnią dobrą stroną → pętla bez końca, radio nie reaguje (też Opus, Speex) | potwierdzony | niska (bardzo rzadki), skutek ciężki |
| N7 | ESP32 `i2c_link_stm32.cpp:471` | Kolejność odczytów: fałszywe DOWN tuż po powrocie łącza (ok. 6 s przerwy) | potwierdzony | niska |
| N8 | ESP32 `bt_audio.cpp:696–707` | Wynik startu I2S i BT ignorowany: STM32 dostaje ON, a BT milczy; następne On nic nie daje, pomaga Off | potwierdzony | niska |
| N9 | `comunicationProtocol.h:104–105` | Klucze NVS silnika bez `\0`; dziś działa przypadkiem | częściowo | żadna do wdrożenia silnika |
| N10 | ESP32 `keyboard.cpp:31` | Jeden krok FF / FR więcej po puszczeniu klawisza (okno kilku µs) | częściowo | pomijalna – nie poprawiać |

**Uzgodnione przez weryfikację kierunki poprawek (tylko nasze pliki):**
- **N1 + N4:** flaga `static volatile bool scanActive`. Handlery GPIO po `gpio_intr_disableAll()`: gdy ustawiona – `return`, inaczej ustawić; gdy `gptimer_start()` się nie uda – skasować przed `enableAll()`. Callback timera: gdy nieustawiona – `return pdFALSE`. Koniec obsługi: skasować, potem `enableAll()`. Bez `ESP_ERROR_CHECK` w przerwaniu.
- **N2:** w `checkFileResult()` nie zgłaszać `FR_INT_ERR` (plik pominięty); w `walkAudioFiles()` uszkodzony katalog jak koniec katalogu. Nie ponawiać `f_readdir` na tym samym katalogu. Wymuszenie: w czasie grania `set var audioFileMemory[1].err = 2`.
- **N3:** gdy `curretDevice == peripheryDevices`: najpierw `audioDevices->execCurrentReturnInit(this)`, potem `buildExecutableButtonsArrayEmpty()`, na końcu ReturnInit peryferium. Wymuszenie: BT, korektor, reset ESP32.
- **N5:** odrzucić więcej niż 8 kanałów przed `vorbis_synthesis_init()`; po nim sprawdzić `dsp.pcm[i]` i próbny `decoderMemoryAlloc()` na kanały × blok × 4 B.
- **N6:** `if (link.end <= start) { break; }` przed `start = link.end;`.
- **N7:** najpierw `isUp()`, potem `lastKeepaliveTick`, na końcu `xTaskGetTickCount()`.
- **N8:** po `start()` sprawdzić `i2s->isActive()` i `esp_bluedroid_get_status()`; przy błędzie log i `btAudioDeviceOff()` (flaga `btAudioDeviceOn_Off` musi być wcześniej `true`).
- **N9:** dopisać `0x00` w obu tablicach.

### Błędy w bibliotekach (nie poprawiać plików biblioteki)
- **A3 (ESP32):** wyciek przy pełnej kolejce i brak kontroli `malloc` przy tytule utworu. `components/ESP32-A2DP/src/BluetoothA2DPSink.cpp` (ok. 352–385, 477–479, 958), `BluetoothA2DPCommon.cpp` (ok. 519–529). Objaw: rzadko ubywa pamięci, przy braku RAM restart ESP32. Możliwe obejście: nadpisać metodę w naszej klasie `BluetoothA2DPSinkExt` (`bt_audio.h`).
- **Y5 (ESP32):** uszkodzony NVS → włączenie BT restartuje ESP32. `BluetoothA2DPCommon::init_nvs()` ma `ESP_ERROR_CHECK(err)`, wołane z `BluetoothA2DPSink::start()`. Dawniej nieosiągalne (ESP32 restartował się już przy starcie), po C9 radio startuje i działa do włączenia BT. Dwa typowe błędy NVS (`NO_FREE_PAGES`, `NEW_VERSION_FOUND`) naprawia konstruktor `NVS`. Obejście: metoda jest `virtual` – nadpisać w `BluetoothA2DPSinkExt` (najpierw sprawdzić, czy stos BT działa bez NVS). Wymuszenie: zmienić wynik `nvs_flash_init()` debuggerem.
- **Y3 (STM32):** zacięty pendrive blokuje procesor. `usbh_msc.c` ok. 824–830 (ST): pętla bez oddania CPU. Dziś nie przeszkadza (tylko skan, priorytet 0), ważne przed graniem z USB. Limit liczyć z `xTaskGetTickCount()`, nie z `phost->Timer`.

### Nasz kod, odłożone
- **B5 (ESP32), przed strojeniem FM:** po kalibracji pętla silnika w `StepperOptoPowerOFF.cpp` (ok. 308–384, `for (;;)`) nigdy się nie kończy; dziś niegroźne, STM32 nie wysyła komend silnika. Sam `return` nie wystarczy: ruch trzeba przerywać też, gdy w jego trakcie przyjdzie kalibracja (`!isCalibrated`).
- **DETANT (ESP32):** `DETANT1_GPIO_STATE 0x11` (`main/hwConfigFile.h`, użyte jako `0x11` w `keyboard.cpp`) to liczba szesnastkowa, więc warunek nigdy nie jest spełniony; miało być `0b11`. Poprawka zmieni działanie gałek – tylko po próbie użytkownika.
- **D2:** nieużywany kod silnika, FM i DAB zostaje (decyzja użytkownika 2027-01-01).
- **Nie usuwać:** `ledsController::pLeds`, `COLOR_RED_GREEN_BLUE`, `i2cQueue4DynamicData::QueueMessagesWaiting` (używane).

### Przed wersją Release – decyzje użytkownika (pliki CubeMX / konfiguracja)
- **C3, C12:** błąd krytyczny (`Error_Handler`, HardFault, `configASSERT`, błąd HAL przy starcie I2S / I2C / SDMMC) zatrzymuje radio na zawsze; brak watchdoga. Propozycja: w Release zapis przyczyny i reset, po kilku błędach wyłączenie.
- **Y2, C10:** zapis pod adres 0 trafia w ITCM i nie daje błędu. Propozycja: region MPU „bez dostępu” 0x0 / 64 KB (CubeMX), razem z C3.
- **C14:** Release zbudowany od nowa 2027-01-01: startuje i gra MP3 z SD; pozostałych formatów w Release nie sprawdzano. **C15:** ESP32 nie ma konfiguracji Release (`sdkconfig`).
- **C16, porządki:** `bt_audio — kopia.*`, `i2c_engine/*.bak`, `debug.log`, `sdkconfig.old` w repozytorium; literówka `main.c:37`. Usunąć dopiero po zgodzie.
