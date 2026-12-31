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

## SD-2: karta wyjęta dokładnie w chwili zlecenia odczytu – granie stoi do resetu (2026-12-31, udawane debuggerem)

- **Objaw:** po ponownym włożeniu karty radio nie gra i nie reaguje na klawisze odtwarzacza; inne źródła działają. Powtórzyło się w teście `otwieranie.py`. W `wyjecie.py` (granie, pauza, FF, FR) nie wystąpiło, bo trzeba trafić między sprawdzenie karty a polecenie odczytu.
- **Przyczyna (odczytana z rejestrów na radiu):** `HAL_SD_ReadBlocks_DMA()` najpierw włącza odbiór danych, potem wysyła polecenie. Gdy karta nie odpowie, HAL zwraca błąd i ustawia stan `READY`, ale odbioru nie wyłącza (`STA` = 0x81000: `DPSMACT`; `DCTRL` = 0x92, blok 512 B). `SD_abortTransfer()` (`FATFS/Target/sd_diskio.c:648`) resetuje układ tylko przy stanie `BUSY`, więc go pomija. Następna inicjalizacja karty dochodzi do `SD_FindSCR()`: układ nie przyjmuje nowych ustawień, dane nie przychodzą, a pętla ma limit `SDMMC_DATATIMEOUT` = 3000000 ms (50 min). Stoi task `mediaDetect`, a odtwarzacz czeka na kartę.
- **O co chodzi, prosto:** radio prosi kartę o dane i od razu włącza „odbiornik”. Gdy karta straci styk dokładnie w tej chwili, prośba przepada, a odbiornik czeka dalej. Funkcja sprzątająca `SD_abortTransfer()` pyta tylko „czy trwa odczyt?” (stan `BUSY`), dostaje odpowiedź „nie” i odbiornika nie wyłącza. Po ponownym włożeniu karty nie da się jej uruchomić, więc granie z SD stoi do resetu. Poprawka dodaje drugie pytanie: „czy odbiornik nadal czeka?”; jeśli tak, układ karty jest resetowany tak samo jak przy przerwanym odczycie. W zwykłej pracy, gdy nic nie czeka, warunek niczego nie zmienia.
- **Propozycja (NIEWPROWADZONA, czeka na zgodę użytkownika):** `02_Firmware/02_STM32/Radio_main/FATFS/Target/sd_diskio.c`, linia 650, w `USER CODE`; flaga i makro są już w HAL, nic nowego nie powstaje:

  ```diff
  -  if (hsd1.State == HAL_SD_STATE_BUSY)	//odczyt zlecony i niezakończony
  +  if ((hsd1.State == HAL_SD_STATE_BUSY)	//odczyt zlecony i niezakończony
  +      || ((hsd1.State != HAL_SD_STATE_RESET) && __HAL_SD_GET_FLAG(&hsd1, SDMMC_FLAG_DPSMACT)))	//karta nie przyjęła polecenia odczytu: HAL ma stan READY, a układ dalej czeka na dane
  ```
- **Jak sprawdzić:** `python otwieranie.py 66,3 0.02 0.06 0.12 0.2 0.3` – po każdej próbie ma zagrać pierwszy plik karty; potem `wyjecie.py gpfr`.

## KODEKI-1: czego odtwarzacz nie gra i czego nie sprawdzono (2026-12-30)
Do przejrzenia z użytkownikiem zaraz po zakończeniu kodeków (`KONTEKST_MP3.md` 9.0).

### Podsumowanie z oceną (2026-12-30)
Poważność: **W** = wysoka (radio się zawiesza albo zwykłe pliki nie grają), **Ś** = średnia (słychać albo przeszkadza w obsłudze), **N** = niska (rzadkie pliki, prawie niesłyszalne). **Klasy W dziś nie ma.** Trudność naprawy to ocena z kodu, nie próba. Szczegóły i miejsca w kodzie: lista niżej.

| Nr | Co | Poważność | Naprawa |
|---|---|---|---|
| K1 | ALAC: 31–45 % procesora, wynik waha się między próbami tego samego pliku (raz 22 %); braków 0. Przeniesienie plików nic nie zmieniło: 45 % było też przed nim | N | nic nie trzeba; przyczyna wahań nieustalona |
| K2 | APE: cisza po FF / FR. **Cofanie poprawione 2026-12-31** (zapis stanu dekodera co 0,1–0,3 s z ostatnich 16 s): po zwykłym słuchaniu 2 braki na skok (ok. 0,1 s) w High. Zostaje FF i cofanie w miejsce przeskoczone: do ok. 1 s, w plikach o długich ramkach kilka sekund | N | w przód nie da się: trzeba liczyć od początku ramki; cache skróci |
| K3 | APE bez cache: Extra High (4000) 196 % procesora, rwie się; Insane (5000) 803 %; High (3000) 81 %, gra. **Próba z I-Cache i D-Cache 2026-12-31: Extra High 54 %, gra bez braków; High 28 %; Insane 211 %, nadal się rwie** | Ś | włączyć oba cache w CubeMX. Insane: nie do naprawy, procesor za wolny (można pomijać takie pliki z logiem) |
| K4 | Bez cache: TTA 96 kHz / 24 bit 101 %, rwie się; APE 96 kHz Fast 91–94 %, rwie się po pierwszym FF / FR; WavPack 96 kHz 63 %, gra. **Próba 2026-12-31: z samym I-Cache wszystkie trzy grają bez braków (75 / 62 / 37 %), z obydwoma 37 / 43 / 23 %** | Ś | włączyć cache w CubeMX (wystarczy I-Cache) |
| K5 | Zmiana częstotliwości w środku pliku: MP3, AAC i OGG sprawdzone na radiu 2026-12-30, działa. Zostało tylko przejście między częściami sklejonego Opus | N | nic do naprawy |
| K6 | Długi Musepack SV7: brak pliku do sprawdzenia. HE-AAC v2 i stratny WavPack sprawdzone na radiu 2026-12-31: grają bez braków | N | test na radiu, gdy będzie plik |
| K7 | OGG, Opus, Speex, WavPack, TTA: krótka cisza po skoku (ok. 0,1–0,5 s; TTA niezmierzone) | N | nie warto: dekoder musi się rozpędzić |
| K8 | Opus 510 kbit/s: 2 braki na samym początku pliku (`max_510k.opus`) | N | nie jest mała (sprawdzone w kodzie 2026-12-31): DMA rusza dopiero przy obu pełnych połowach `i2sBuffer`, więc więcej zapasu = większy bufor (RAM) w `device_audioFilesPlayer.h`. Dla 2 braków nie warto |
| K9 | HE-AAC: wysokie tony o ok. 1–2,5 dB głośniejsze niż w `ffmpeg` | N | trudna: wewnątrz biblioteki `pvaac` |
| K10 | Wznawianie krótkich plików poprawione 2026-12-31 (`resumeFile()`: za miejscem wznowienia wystarczy 1/8 małego pliku), sprawdzone na radiu na `venture.mid`. Zostaje: MIDI z kilkoma nutami na długi czas = plik urywa się za wcześnie; to samo robi sztuczny APE z samą ciszą | N | średnia: odtwarzacz liczy postęp w bajtach pliku, trzeba by zmienić jego zasadę |
| K12 | WMA po wyjęciu karty: cisza od razu (poniżej 1 s), ale piny I2S w high-Z dopiero po 3–6 s (inne formaty 0,4–2,5 s) | N | nie warto; prawdopodobnie dekoder kilka razy z rzędu próbuje czytać i czeka na błąd karty |
| K13 | WMA: krótka cisza po FF / FR, ok. 1–2 braki na skok (14–18 po 15 skokach) w plikach 44,1 kHz; przy 8 kHz brak | N | nie warto; cache pewnie skróci (niezmierzone) |
| K14 | Długi M4A / MP4 w kawałkach (1 h, 3600 kawałków): rusza po ok. 4 s, w tym czasie klawisze i wyjście z SD czekają | N | średnia: czytać nagłówki kawałków w trakcie grania, nie wszystkie przy otwarciu |
| K16 | MOD / XM / S3M / IT: moduł po rozpakowaniu zajmuje 1,5–4 razy więcej RAM niż plik, bo biblioteka trzyma każdą nutę w 8 B, a próbki bez kompresji. Nie mieści się np. `river boat.it` (512 KB → 1,4 MB), `alien incident…s3m` (293 KB → 1,1 MB). Plik jest pomijany z logiem `no decoder or out of memory` | N | **nie będzie naprawiane – ograniczenie sprzętu (RAM)** (użytkownik 2026-12-31). To obsługa błędu, nie usterka: za duży plik jest pomijany i rusza następny |
| K17 | MOD / XM / S3M / IT: krótka cisza po FF / FR, zwykle 0,1–0,2 s (0–4 braki), przy dużych modułach do 0,35 s | N | **nie będzie naprawiane – ograniczenie sprzętu (szybkość procesora)**, zaakceptowane dla kodeków retro (użytkownik 2026-12-31). Biblioteka skacze tylko na początek wzoru, dalej nuty trzeba przejść (już bez miksowania) |
| K18 | SID: najcięższe pliki RSID rwą się bez cache (`Arkanoid.sid`: 123 % procesora) | N | **sprawdzić po włączeniu I / D cache** (na próbę przed ostatnim przyspieszeniem: 41 % z oboma); jeśli gra czysto – usunąć wpis |
| K19 | SID: cisza po FF ok. 1,1–1,6 s, po FR do ok. 1 s: program C64 trzeba wykonać od najbliższego zapisu stanu (co 5 s) do nowego miejsca | N | ograniczenie sprzętu (szybkość procesora); po włączeniu cache zmierzyć ponownie, powinna być ok. 3 razy krótsza |
| K20 | SID: plik poniżej ok. 1 KB kończy się przed 3 minutami (każde wywołanie dekodera musi oddać 1 bajt pliku); prawdziwe pliki są większe | N | nie warto |
| K21 | Gry: plik niemieszczący się w RAM jest pomijany (np. VGM 656 KB po rozpakowaniu potrzebuje ok. 860 KB) | N | ograniczenie sprzętu, jak K16 |
| K22 | Gry: cisza po skoku. SPC do ok. 2 s, NSF i GBS 0,3–0,7 s, VGM z YM2612 FF bez ciszy, FR do ok. 1,7 s: jak K19, emulator musi dojść do nowego miejsca | N | ograniczenie sprzętu; po włączeniu cache zmierzyć ponownie |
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

**Proponowana kolejność:** I-Cache i D-Cache (K3, K4) → reszta tylko, gdy będzie przeszkadzać.

### Szczegóły
- **Wyjęcie karty przy małym pliku (MIDI):** poprawione 2026-12-31 w `audioFilesPlayer::decodeFile()`: `isMediaReady()` jest sprawdzane przed każdą ramką, nie tylko w pauzie. Nie cofać: mały plik jest cały w `fileBuffer`, więc błędu odczytu nie będzie i muzyka grałaby do końca utworu.
- **M4A / MP4 w kawałkach (`moof`):** od 2026-12-31 gra (`audioFilesPlayerM4aFile::openFragments()`). Sprawdzone na PC i na radiu, na plikach zrobionych `ffmpeg` (AAC i ALAC, DASH, CMAF, film): próbki jak w `ffmpeg`, skoki do ok. 75 ms. Przy otwarciu czyta nagłówki wszystkich kawałków, więc długi plik z krótkimi kawałkami rusza z opóźnieniem: 1 h po 1 s (3600 kawałków) ok. 4 s; w tym czasie klawisz następny / poprzedni i wyjście z SD też czekają. Czas ramki bierze z drugiej ramki pliku; plik, w którym czasy ramek są różne, gra, ale skok może trafić obok.
- **M4A / MP4 ucięte bez `moov`, tabela `stz2`:** plik pomijany, log „M4A: no decoder or out of memory”. Sprawdzone: `uciety.m4a` na PC i radiu.
- **AAC 5.1:** nie gra (na PC 0 próbek). Miejsce: `device_audioFilesPlayer_aac.cpp`, biblioteka `pvaac` obsługuje najwyżej 2 kanały.
- **HE-AAC:** wysokie tony ok. 1–2,5 dB głośniejsze niż w `ffmpeg` (do ok. 6 dB przy 18–20 kHz w `sbr_48`) – cecha biblioteki `pvaac`. Na radiu gra (obciążenie do 37 %); FF, FR, pauza, następny / poprzedni na pliku `.aac` sprawdzone 2026-12-30.
- **HE-AAC v2 (parametryczne stereo):** na PC gra (2 pliki, zgodność z `ffmpeg` 0,999 w pliku `al_sbr_ps_06_new.mp4`, skoki do 56 ms, ok. 650 uszkodzonych plików bez błędu pamięci). **Testować tylko 32-bitowym programem (`pc\b32.sh`, `HOST=.../host32.exe`):** `ps_allocate_decoder.cpp` w `pvaac` zakłada wskaźniki 4-bajtowe, więc 64-bitowy `host.exe` się wywala; na STM32 (32 bity) tego błędu nie ma. Różnica wobec `ffmpeg` w `al_sbr_ps_04_new.mp4` (wyjaśniona 2026-12-31): przez ok. 1 s, w paśmie 0,5–2 kHz, prawy kanał ma inną fazę przy tej samej głośności; reszta pliku różni się najwyżej o pojedyncze jednostki. To pasuje do opcjonalnych parametrów IPD / OPD, których nie ma w kodzie `pvaac` (K15). Na radiu niesprawdzone.
- **MIDI:** krótkie pliki wznawiają się od swojego miejsca (poprawione 2026-12-31 w `audioFilesPlayer::resumeFile()`), tylko w ostatniej 1/8 grają od początku; plik z dwiema nutami na 200 s urywa się wcześniej (za mało bajtów na czas utworu, `device_audioFilesPlayer_midi.cpp`, `openFile()`, `MAX_PCM_SAMPLES`). MIDI w pliku RIFF (`.rmi`): od 2026-12-31 gra, sprawdzone na PC i na radiu.
- **WavPack:** przy FF / FR krótka cisza (2–5 połówek bufora I2S po 46 ms na skok): biblioteka wczytuje cały blok i dekoduje w nim do 0,5 s dźwięku, zanim trafi w miejsce (`WavpackSeekSample64()`, wołane z `audioFilesPlayerDecoderWavpack::seekTo()`). W zwykłym graniu braków nie ma. Nie grają (plik pomijany): powyżej 96 kHz, DSD, pliki sprzed wersji 4. 96 kHz / 24 bit gra na radiu (63 %). Tryb stratny: na PC zgodny z `ffmpeg` do ±1 (2026-12-31), na radiu niesprawdzony.
- **Musepack SV7:** wznowienie w środku bardzo długiego pliku może trwać kilka sekund: SV7 nie ma tabeli miejsc, więc `mpc_demux_seek_sample()` (`Third_Party/musepack/libmpcdec/mpc_demux.c`) przechodzi ramka po ramce od początku. Wniosek z kodu, na radiu niesprawdzony (plik testowy ma 12 s). SV8 ma tabelę.
- **TTA:** 44,1 kHz zajmuje 43 % procesora, 96 kHz / 24 bit 101 % i się rwie (`Testy2/TTA/tta_96k_24.tta`, 2026-12-30). Miejsce: `get_samples()` w `Third_Party/libtta/ttadec.c`. Pomóc może włączenie I-Cache. Nie grają: TTA2, pliki z hasłem, więcej niż 2 kanały. Skok zawsze dekoduje od początku ramki (1,04 s), stąd krótka cisza (`audioFilesPlayerDecoderTta::seekTo()`).
- **APE, wyższe poziomy kompresji (zmierzone 2026-12-30, 44,1 kHz):** Fast 39 %, Normal 58 %, High 81 % – grają; Extra High 196 % i Insane 803 % – rwą się (filtry 18 i 97 razy dłuższe niż w Normal). Na PC wszystkie dekodują się poprawnie. Miejsce: `filterStep()` w `Third_Party/monkeysaudio/apeDecoder.c`. Pomoże I-Cache (Normal: 68 → 49 %, próba przez debugger) i D-Cache.
- **APE a cache (szacunek 2026-12-30, do sprawdzenia pomiarem):** z I-Cache Normal spadł na próbę z 68 do 49 %, czyli o ok. 1/4; D-Cache niemierzony.

  | Poziom | Bez cache (pomiar) | Z samym I-Cache (szacunek) | Wniosek |
  |---|---|---|---|
  | Fast / Normal | 39 / 58 % | ok. 30 / 45 % | gra, większy zapas |
  | High | 81 % | ok. 60 % | gra, bezpieczniej |
  | Fast 96 kHz | 91 % | ok. 65–70 % | gra, bezpieczniej |
  | Extra High | 196 % | ok. 140–150 % | sam I-Cache nie wystarczy; z D-Cache niepewne |
  | Insane | 803 % | ok. 600 % | nie zagra |

  **POMIAR 2026-12-31 (cache włączone na próbę przez debugger, `cache_i.py`, `cache_d.py`; reset je wyłącza; kod bez zmian):**

  | Plik | Bez cache | I-Cache | I + D-Cache |
  |---|---|---|---|
  | APE Fast / Normal | 39 / 58 % | 28 / 40 % | 18 / 22 % |
  | APE High | 81 % | 61 % | 28 % |
  | APE Extra High | 196 %, rwie się | 165 %, rwie się | **54 %, 0 braków** |
  | APE Insane | 803 % | 725 % | 211 %, rwie się |
  | APE Fast 96 kHz | 91 % | 62 % | 43 % |
  | TTA 96 kHz / 24 bit | 101 %, rwie się | 75 % | 37 % |
  | WavPack 96 kHz / 24 bit | 63 % | 37 % | 23 % |

  **Zwykłe pliki, każdy format** (najwyższe obciążenie w 8 s grania, `obciaz.py`, 0 braków we wszystkich 45 próbach; Speex 32 kHz, Opus i WMA 48 kHz, reszta 44,1 kHz):

  | Format | Bez cache | I-Cache | I + D-Cache |
  |---|---|---|---|
  | APE (`sh3.ape`) | 52 % | 37 % | 20 % |
  | ALAC (`luckynight.m4a`) | 41 % | 17 % | 12 % |
  | Opus (`paper_lights.opus`) | 41 % | 27 % | 12 % |
  | TTA (`inside.tta`) | 41 % | 32 % | 15 % |
  | MIDI (`venture.mid`) | 39 % | 20 % | 10 % |
  | HE-AAC (`nero_heaac.mp4`) | 31 % | 21 % | 9 % |
  | WMA v2 (`v2_48k_st_1000.wma`) | 24 % | 16 % | 10 % |
  | WavPack (`minuet_g.wv`) | 23 % | 15 % | 9 % |
  | MP3 (`soundhelix4.mp3`) | 20 % | 15 % | 6 % |
  | OGG Vorbis (`sample2.ogg`) | 20 % | 15 % | 6 % |
  | M4A (AAC) (`sample2.m4a`) | 17 % | 12 % | 6 % |
  | Speex (`minuet_g.spx`) | 17 % | 13 % | 6 % |
  | Musepack SV7 (`inside_sv7.mpc`) | 16 % | 13 % | 6 % |
  | AAC (`sample1.aac`) | 15 % | 11 % | 5 % |
  | FLAC (`sample1.flac`) | 12 % | 11 % | 6 % |

  Cofanie w APE High po zwykłym słuchaniu, 4 skoki: braki 22 → 6 → 0. APE 96 kHz po FF / FR przestał się rwać. Z oboma cache: ALAC 15 %, WMA 8 %, MP3 6 %, MIDI 6–13 %, HE-AAC 8 %; bufor I2S zgodny ze wzorcem (WMA, ALAC). To krótka próba (kilka minut), nie zastępuje testów z 9.8: I2C z ESP32, źródła, wyjęcie karty, 1 h grania.
  **Wniosek Claude z pomiaru: APE może zostać, pomijać tylko Insane.** **DECYZJA UŻYTKOWNIKA po włączeniu obu cache i powtórzeniu `Testy2/APE`:** gdy z APE nadal będzie problem, użytkownik zdecyduje, czy kodek zostaje. Do wyboru: zostawić; pomijać z logiem tylko Insane (ew. Extra High); usunąć APE (katalog `monkeysaudio`, 7 KB).
- **APE, cisza po FF / FR:** dekodować można tylko od początku ramki, a ramka trwa 1,7 s (Fast–High), 6,7 s (Extra High i pliki 3.95–3.97) albo 27 s (Insane). Radio liczy po cichu od początku ramki do wskazanego miejsca; w `sh3.ape` trwa to do kilku sekund i szybko naciskane klawisze się zlewają. Miejsce: `audioFilesPlayerDecoderApe::seekTo()`. Od 2026-12-31 dekoder zapamiętuje stan (`saveState()`, `loadState()`, do 64 KB sterty), więc cofanie w miejsce niedawno grane jest szybkie.
- **APE, czego nie gra (plik pomijany):** pliki sprzed wersji 3.95, zmiennoprzecinkowe, 32 bity, więcej niż 2 kanały. Uszkodzona ramka (dawne K11, poprawione 2026-12-31): próbka spoza zakresu pliku = reszta ramki pominięta; w próbach szum 0–4 ms (było do 14 ms). Suma kontrolna ramki nic by nie dała: znana jest dopiero, gdy cała ramka już zagrała. Sztuczny plik z samą ciszą (190 B na 12 s) kończy się za wcześnie: odtwarzacz potrzebuje co najmniej 1 bajtu na każde wywołanie dekodera (`audioFilesPlayerDecoderTimeline::decodeFrame()`).
- **WMA (2026-12-31):** miejsce po skoku zależy od czasów zapisanych w pliku. Zwykle błąd do 25 ms, ale w jednym pliku `.asf` z archiwum FFmpeg (`saltnpepa-doyouwantme.asf`) do 0,4 s, bo czasy w nim są niedokładne; słychać tylko inne miejsce skoku. `audioFilesPlayerDecoderWma::seekTo()`. Poważność N, nie warto poprawiać.
- **Funkcje `inline` w bibliotekach (rozstrzygnięte):** projekt kompiluje się z `-O0`, więc GCC ich nie wstawia mimo `#pragma GCC optimize ("O2")`. Wymuszenie (`always_inline`) mają APE (107 → ok. 70 %), TTA (52 → 50 %), AAC, ALAC, Tremor i Opus. W MIDI, WavPack, Musepack i Speex sprawdzone na radiu: nie pomaga albo pogarsza (MIDI 33 → 40 %, WavPack 35 → 39 %, Speex 26 → 29 %), więc tam go nie ma.
- **Uszkodzone pliki, powtórka 2026-12-31:** 2400 nowych (WMA, M4A w kawałkach, `.rmi`, APE, HE-AAC v2, stratny WavPack), 0 błędów pamięci i zawieszeń; 1 plik zniknął z dysku także przy ponowieniu.
- **Testy uszkodzonych plików na PC:** kilka procent popsutych plików blokuje i usuwa prawdopodobnie Bitdefender (kod 2 programu testowego) – to nie błąd dekodera.

## PWR-1: po power off / on z wpiętym COM radio nie zaczyna od początku (użytkownik 2026-12-31)

- **Objaw:** diody HMI znów mają złe kolory i zostają takie także po wyłączeniu i włączeniu przyciskiem Power. Zasilanie z COM (COM10) trzyma ESP32, więc nie startuje on od nowa.
- **Co wynika z kodu:** power off z wpiętym COM wyłącza tylko przekaźnik (5 V i 12 V). ESP32 działa dalej z całą pamięcią i co 1 s wysyła do diod ostatnią ramkę kolorów (`humanMahineDisplayLeds()`). STM32 po 2 s robi tylko `Init` bieżącego źródła (`device_powerOff.cpp`, koniec `radioPowerOff()`), reszta obiektów zostaje. Bez COM oba układy tracą zasilanie i startują od zera.
- **Odczyt 2026-12-31 (bez zatrzymywania):** STM32 zleca turkusowy (0,128,128). Zapisano wtedy „led1 i led2 turkusowe”, ale to raczej źle odczytane: każda dioda ma dwa kolory po 3 bajty, więc sześć turkusowych bajtów to sama led1, czyli zwykły stan Aux. Nowa ramka z STM32 zawsze nadpisuje wszystkie trzy diody, więc sama stara pamięć ESP32 nie tłumaczy trwałych złych kolorów. **Do sprawdzenia (niepotwierdzone):** 1) linia danych – LED-1 niżej; 2) po odłączeniu 5 V ESP32 dalej nadaje na DIN niezasilonych diod i podaje im napięcie przez pin danych, więc mogą nie wystartować poprawnie.
- **Propozycja użytkownika:** przy power off wyzerować wszystkie obiekty, przy power on zaczynać od początku. Możliwości, gdy zasilanie nie zniknie: a) oba układy same się restartują (najprostsze, stan jak po zimnym starcie) – **wymaga zmiany decyzji 2026-12-07 „bez resetów MCU”** (`KONTEKST_I2C.md`), dotyczyłoby tylko power off, nie błędów łącza; b) ESP32 przy power off gasi diody i trzyma GPIO16 w stanie niskim, a po włączeniu wysyła kolory od nowa. Power on jest sprzętowy i ESP32 go dziś nie widzi – trzeba by ustalić, po czym go rozpozna.
- **Zmiana wymaga:** decyzji użytkownika i zgody na diff (kod STM32 i ESP32, nie kodeki).
- **Jak sprawdzić:** COM10 wpięty, zapamiętać kolory, power off, power on: kolory i źródło jak po zimnym starcie; to samo bez COM10. Porównać `ledy.py` (narzędzia testowe) z tym, co widać.
- **Sprawdzanie kamerą (użytkownik 2026-12-31, dotyczy też LED-1):** kamera USB ustawiona nieruchomo na diody i podświetlenie, COM10 wpięty. **Bez ciągłego obrazu: jedno zdjęcie po każdym wysłanym ustawieniu.** Kolejność:
  1. trzy diody zgaszone: na zdjęciu świeci samo podświetlenie (8 diod, biel; steruje nim sam ESP32, z STM32 nie da się go dziś zmienić ani zgasić). Tło bez podświetlenia: zdjęcie po power off;
  2. kalibracja miejsca: osobno led1, led2, led3, po jednym zdjęciu – wiadomo, co gdzie jest;
  3. kalibracja kolorów: każdy kolor używany w programie na każdej diodzie – wiadomo, jak kamera go widzi;
  4. szukanie błędu: power off / on, zmiana źródła, utrata łącza; po każdym kroku zdjęcie i porównanie z tym, co zleca STM32 (`ledy.py`) i co jest w ramce RMT ESP32: dobre w obu, a złe na zdjęciu = linia danych albo zasilanie diod; złe w RMT = program ESP32.
  Punkty 1–3 oraz zmiana źródła i utrata łącza zrobione 2026-12-31 (wyniki: LED-1). **Zostało najważniejsze: power off / on z wpiętym COM10**, zdjęcie po wyłączeniu i po włączeniu. Przycisk Power naciska użytkownik.

## LED-1: złe kolory diod na BT: led1 zielona, led2 czerwona, led3 czerwona (2026-12-30, powtórzyło się 2026-12-31, patrz też PWR-1)

- **Objaw:** zgłoszenie użytkownika na BT; po jakimś czasie diody same zaświeciły dobrze. Powinno być: led1 niebieska, led2 zgaszona, led3 zielona (połączony) albo miga czerwony / zielony.
- **Miejsce:** podejrzany sprzęt, płytka `01 Hardware - developement/03b ESP32 bluetooth & HMI/`: **na płytce użytkownika nie ma Q3 (BSS138), R42 ani R43; GPIO16 ESP32 jest połączony wprost z DIN diod** (użytkownik 2026-12-30). Program: `ESP/Leds/Leds_backlight.cpp` (`ledStripRefresh()`), `ESP/tasksFunctions/tasksFunctionsLeds.cpp` (`humanMahineDisplayLeds()`). STM32 takiego układu kolorów nie ustawia.
- **BŁĄD ZŁAPANY 2026-12-31, ok. 18:36, po power off / on z wpiętym COM i resecie obu układów: diody zamarły i nie przyjmują nowych kolorów.**
  - Widać: led1 zgaszona, ostatnia dioda paska żółta (bez niebieskiego), led3 zielona. Ok. 10 s wcześniej, w trakcie kalibracji silnika, kolory były dobre.
  - ESP32 wysyła dobre ramki: RMT zgodne w 16 odczytach na 16; nóżka GPIO16 ustawiona na RMT i przełącza się w czasie nadawania (`lednoga.py`). Ponad 5 innych wzorów nic nie zmieniło na diodach; nie pomogło najmocniejsze wyjście, inne czasy ani 2,5 s ciszy (`ledbudz.py`).
  - **Wniosek:** przerwa jest za ESP32: przewód / zworka GPIO16 → DIN, złącze albo zablokowana pierwsza dioda paska. Które z nich, nieustalone. Program STM32 i ESP32 wykluczony w tym zdarzeniu.
  - Pierwsze naciśnięcie Power nie włączyło zasilania (diody ciemne, silnik stał), tylko zmieniło źródło; tak działa przycisk przy wpiętym COM.
  - **Silnik:** przy wpiętym COM ESP32 pamięta kalibrację i nie robi jej po włączeniu. Użytkownik 2026-12-31: raczej nie obsługiwać, bo w aucie nie ma COM i oba układy startują od zera. Po resecie ESP32 kalibracja działa (zakres 5581).
- **POMIARY KAMERĄ 2026-12-31 (Claude; program bez zmian, wartości zmieniane w RAM i rejestrach ESP32 przez J-Link):** błędu nie udało się wywołać.

  | Sprawdzone | Wynik |
  |---|---|
  | STM32 → I2C → ESP32 → diody: 6 źródeł, serie 2–5 szybkich zmian, wszystkie pozycje korektora i powrót | zlecenie, ramka RMT i zdjęcie zgodne |
  | Utrata łącza na 14 s (STM32 zatrzymany) i powrót | karuzela, potem dobre kolory |
  | Podświetlenie: każda z 8 diod i 7 wzorów | dobre |
  | Czas zera (program: 0,3 µs) | dobrze do 0,488 µs, od 0,5 µs wszystko białe |
  | Czas jedynki (program: 0,9 µs) | dobrze od 0,5 µs, przy 0,488 µs wszystko gaśnie |
  | Przerwa między ramkami (program: 300 µs) | 50 µs wystarcza, 10 µs nie (zostają stare kolory) |
  | Najsłabsze wyjście GPIO16 (0 zamiast 2), podświetlenie włączone | dobre, także przy zerze 0,475 µs |
  | 494 ramki z losowymi kolorami, ok. 16/s | 0 błędów |

  **Tylko odczyt, bez wymuszania:** ramka w RMT porównana z buforem kolorów 249 razy na BT (miganie led3) i 238 razy z utratą łącza na 36 s: żadnej przesuniętej ani złej ramki.
  **Jedno zdarzenie do zapamiętania:** w teście wymuszającym ok. 16 ramek/s przez J-Link (`leddlugo.py`) ESP32 zrestartował się programowo (przyczyna resetu 12), a po restarcie w RMT raz było led3 = (0,0,64) zamiast (0,0,128), czyli ramka przesunięta o 1 bit. Najpewniej skutek samego testu (częste zatrzymania, ręczny start nadajnika), log z chwili resetu nie był zbierany; w odczytach bez wymuszania się nie powtórzyło. `leddlugo.py` puszczać tylko z włączonym `esplog.py`.
  **Wnioski:** próg diod to ok. 0,49 µs, więc zero ma ok. 0,19 µs zapasu, a jedynka ok. 0,4 µs; `LED_TYPE_WS2812B_V5` (0,3 / 0,6 µs) zmniejszyłby zapas jedynki do ok. 0,1 µs, więc **nie zmieniać**. Za niski poziom sygnału i czasy nie są przyczyną w normalnej pracy; rzadkich zakłóceń (raz na kilka godzin) krótki test nie wyklucza. Główny podejrzany: power off / on z wpiętym COM (PWR-1).
  **Kamera:** nie ma ustawiania naświetlania. Przy jasności 128 środek diody jest biały, kolor widać tylko w poświacie; przy 2–16 widać go wprost. Położenie na zdjęciu 640x480: led1 (215,172), led2 (472,136), led3 (476,177), podświetlenie pośrodku, dioda 0 z prawej.
  **Narzędzia** (`D:\MustangRadio_narzedzia_testowe_2026-12-30\`, Python z OpenCV): `espocd.sh` (serwer J-Link, najpierw), `esp.py`, `ledcam.py`, `ledstm.py`, `ledklaw.py`, `ledprog.py`, `ledsila.py`, `ledgap.py`, `ledpasek.py`, `ledlink.py`, `ledszybko.py`, `leddlugo.py`. Po wgraniu innego programu ESP32 adres `LOC` w `ledcam.py` znaleźć od nowa. Nie zostawiać ESP32 zatrzymanego: po 5 s spada łącze.
- **Wcześniejsze podejrzenie (2026-12-30, pomiary wyżej go nie potwierdzają): za niski poziom sygnału.** Karta WS2812B (Worldsemi): jedynka na DIN od 0,7 × VDD, czyli 3,5 V przy 5 V; ESP32 daje najwyżej ok. 3,3 V (gwarantowane tylko 0,8 × 3,3 V ≈ 2,64 V – z kopii danych, nie z oryginału Espressif). Działa bez zapasu, więc zakłócenie albo spadek napięcia przekłamuje bity. Karty dokładnie tej odmiany (WS2812B-B) nie udało się pobrać, jej próg może być inny. **Druga możliwa przyczyna – czasy impulsów (sprostowanie 2026-12-30):** ustawienie biblioteki `LED_MODEL_WS2812` ma niski stan jedynki 0,3 µs; pasuje do starszej karty WS2812B (0,30–0,60), ale nie do WS2812B-V5 (0,58–1,0 µs; próg jedynki V5: 2,7 V albo 0,63 × VDD, zależnie od karty). Wersja diod użytkownika nieznana. Rodzaj diod wybiera się w `chip_config_ESP32_WROOM32D_DEVBOARD.h` (`LED_TYPE_...`, domyślnie `LED_TYPE_WS2812B` = jak dotąd); gdy złe kolory wrócą, wypróbować `LED_TYPE_WS2812B_V5` (0,6 / 0,6 µs).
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
