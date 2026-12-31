# KONTEKST: Mustang Radio – odtwarzacz plików audio (MP3 / AAC / MP4 / WAV / WMA / FLAC …) – „jukebox”

> Stan 2026-12-31: **odtwarzacz gra z karty SD wszystkie tradycyjne formaty** (tabela E w 9.12); testy bez użytkownika zrobione. **Zacząć od 9.0** (lista spraw dla użytkownika); wyniki testów 9.10; nowy kodek 9.12; testy nośnika 9.9. Rzeczy zrobione usunięte 2026-12-31, poprzednia wersja: `git show 5e4e84de:KONTEKST_MP3.md`.
> Zasady pracy jak w `KONTEKST_I2C.md`, sekcja 0 (małe kroki, diff → akceptacja → zmiana, test na sprzęcie).

## 1. Cel
Programowe dekodowanie plików audio z nośnika (źródła w menu STM32: **USB**, **SD**) i odtwarzanie przez wspólną szynę I2S → DAC → TDA741x. Formaty: tabela E w 9.12. Do zrobienia z funkcji „jukebox”: granie z USB, przeglądanie katalogów, listy odtwarzania, wznowienie po wyłączeniu radia (NVS), tagi (ID3, MP4) na wyświetlaczu.

## 2. Stan sprzętu / firmware
- STM32H7A3 (Cortex-M7 280 MHz, FPU podwójnej precyzji, ~1,4 MB RAM). FatFs, SDMMC1, USB Host MSC i I2S1 skonfigurowane.
- **Wspólna szyna I2S → DAC** (STM32, ESP32, Si4689): naraz nadaje jedno źródło, reszta w high-Z. Obsługa w kodzie: STM32 `audioFilesPlayer::i2sOn()` / `i2sOff()`, ESP32 `bt_audio_sink` (`bt_audio.h` – „HIGH-Z”).
- **Tor I2S (ze schematów, 2026-12-23):** STM32 **PA5 = CLK (BCK), PA4 = WS (LRCK), PA7 = SDO** (piny I2S1 / SPI1) → płytka TDA741x, złącze **I2S3** → rezystory szeregowe R18 (BCK), R16 (WCK), R17 (DIN) → DAC **GY-PCM5102** (bez osobnej linii MCLK). Na tym samym DAC: ESP32 przez złącze I2S2, Si468x przez I2S1 – dlatego naraz nadaje tylko jedno źródło, reszta w high-Z.

## 3. Podstawowe decyzje
- Dekoduje STM32H7 (nośniki są w menu STM32, dużo RAM, szybki rdzeń); ESP32 zajęty BT.
- Biblioteki tylko na swobodnych licencjach: bez GPL (Rockbox, libmad, FAAD2) i RPSL (Helix) – użytkownik 2026-12-26.
- **WYMAGANIE BEZWZGLĘDNE – I2S w high-Z na końcu każdej ścieżki wyjścia:** stop, zmiana źródła, błąd nośnika, wyjęcie karty / pendrive'a, power off (`i2sOff()`, testy 9.9).
- Po dekoderach: przeglądanie, listy, powtarzanie, wznowienie z NVS (`KONTEKST_NVS_ZAPISYWANIE_USTAWIEN.md`), tagi na wyświetlaczu.

## 4. Zasady projektowe (użytkownik) – co gdzie leży, co wolno zmieniać
**Gdzie jakie pliki** (`Radio_main/`; pełny układ kodeków: 9.12 „Struktura katalogów”)

| Co | Gdzie |
|---|---|
| Nasze klasy | `.cpp` / `.c`: `Core/Src/SileliS_code/`, `.h`: `Core/Inc/SileliS_code/` |
| Klasa kodeka | `device_audioFilesPlayer_codecs/<kodek>/` (Src i Inc), część wspólna kodeków: `common/` |
| Enumy i struktury klasy | `Core/Inc/SileliS_code/enums_structs/<plik klasy>_enums_structs.h` |
| Ustawienia sprzętu i stałe wspólne | `Core/Inc/hwConfigFile.h` |
| Obce biblioteki | tylko `Middlewares/Third_Party/<biblioteka>/`, z plikiem licencji; żadnych nowych katalogów gdzie indziej |
| Znane błędy | `KONTEKST_ZNANE_BUGI.md`; licencje: `KONTEKST_MONETYZACJA_PODPIS_Ed25519.md` |
| Narzędzia testowe, muzyka, kopie karty | poza repo, dysk D: (9.0) |

**Co zmieniać, a czego nie**

| Plik | Zasada |
|---|---|
| Klasa kodeka, `decoderSwitch.h/.cpp` i jego `enums_structs` | tu dodaje się kodek; Claude zmienia i poprawia sam |
| `device_audioFilesPlayer.h/.cpp` | NIE zmieniać przy kodekach: nie zna formatów. Zmiana tylko za zgodą, po pokazaniu diffu |
| Pozostałe nasze pliki (menu, nośniki, I2C, ESP32) | tylko po pokazaniu diffu z numerami linii i zgodzie |
| Biblioteki w `Third_Party` | nie zmieniać; wyjątek: błąd biblioteki, wtedy zmiana opisana na początku pliku |
| Kod z CubeMX | tylko sekcje `USER CODE`; ustawienia zmienia użytkownik w CubeMX |
| `.cproject` | tylko ścieżki i wykluczenia bibliotek (Debug i Release) |
| `menu_radioMenu_audio_usb.cpp`, klasa `myList` | nie rozwijać / nie ruszać (9.0) |
| Pliki KiCad | zmienia tylko użytkownik; Claude je tylko commituje |

**Styl pracy i kodu**
- Trzymać się tego, co już jest w projekcie. Przed dodaniem funkcji, zmiennej, stałej lub typu sprawdzić, czy podobna już istnieje (graphify, potem grep).
- Bez martwego kodu, nowych metod bez potrzeby i dwóch zmiennych na tę samą wartość. Nieużywane usuwać, ale cudzego kodu nie kasować bez pytania.
- Zabezpieczenie po jednej stronie (STM32), bez powtarzania w ESP32. Priorytety tasków: `tskIDLE_PRIORITY + N`.
- Pola klas w nazwanych strukturach, komentarze i dokumentacja: 9.0 „Zasady menu / led3”.
- Usunięcie katalogu biblioteki nie może psuć kompilacji (`__has_include`).
- Małe kroki: zmiana → kompilacja → test na radiu → commit i push wszystkiego (`git add -A`, bez muzyki i sekretów). Repo ani jego części nie kopiować.
- Testy błędów przez debugger, bez kodu testowego w programie.

## 9. FatFs / nośniki USB i SD – fundament odtwarzacza

> Pliki STM32: `device_fatfs`, `device_sd`, `device_usb`, `CircularBuffer_threadSafe`, `device_audioFilesPlayer`, `device_audioFilesPlayer_decoderSwitch`, `device_audioFilesPlayer_mp3` i po jednym na kodek (od 2026-12-30 w podkatalogach `device_audioFilesPlayer_codecs/<kodek>/`, układ: 9.12 „Struktura katalogów”): `_wav`, `_flac`, `_ogg`, `_opus`, `_aac`, `_m4a`, `_alac`, `_midi`, `_wavpack`, `_musepack`, `_tta`, `_speex`, `_ape`, `_wma`, `_mod` (`.h/.cpp`). Wspólne dla kodeków: `_decoderFile` (drugi uchwyt pliku), `_decoderTimeline` (klasa bazowa dla bibliotek, które same czytają plik i umieją skoczyć do próbki; kodek pisze tylko `seekTo()` i `decodePart()`), `_oggContainer` (strony OGG; skoki według czasu zapisanego w stronach, granice części pliku sklejonego), `_m4aFile` (tabele MP4), `_asfFile` (pakiety ASF, WMA). `_<nazwa>Library.c/.cpp` – kompilują biblioteki z `Middlewares/Third_Party/`.

### 9.0 ZACZĄĆ OD TEGO – następna sesja

#### PRZEKAZANIE PRACY 2026-12-31 (użytkownik przechodzi na inne konto Claude Code) – CZYTAĆ PIERWSZE
**Gdzie stanęło (2026-12-31, po południu):** wszystkie kodeki retro są napisane, wgrane i sprawdzone na radiu. W trakcie testów znaleziony i niepoprawiony błąd obsługi karty **SD-2** (`KONTEKST_ZNANE_BUGI.md`): czeka na zgodę użytkownika na diff.

| Kodek | Napisany | PC | Radio | Zostało |
|---|---|---|---|---|
| MOD, XM, S3M, IT | tak | tak | tak, 15 min | nic |
| SID | tak | tak | tak, powtórzone po przeniesieniu przewijania do klasy wspólnej | nic |
| NSF, SPC, GBS, VGM / VGZ | tak | tak | tak | wyjęcie karty w trakcie otwierania (po SD-2), słuch |

**Jak zbudowany jest dekoder gier** (`02_Firmware/02_STM32/Radio_main/Core/Src|Inc/SileliS_code/device_audioFilesPlayer_codecs/`):
- `common/device_audioFilesPlayer_decoderEmulator` – nowa klasa wspólna dla SID i gier: zapis stanu co 5 s do przewijania (najwyżej 256 KB razem, potem co drugi zapis znika i odstęp się podwaja) oraz koniec utworu po 8 s ciszy.
- `gme/device_audioFilesPlayer_gme` – czytanie pliku i rozpakowanie VGZ; `gme/..._gmeLibrary.cpp` (biblioteka i sterowanie), `..._gmeLibraryOpll.c` (YM2413 / VRC7), `..._gmeLibraryUnpack.c` (puff).
- `Middlewares/Third_Party/game-music-emu`, `puff`; wykluczone w `.cproject` (Debug i Release). Format w kodzie: `AUDIO_FORMAT_GME`, `AUDIO_CODEC_GME`.
- Zmiany w plikach autorów (opis na początku każdego): `emu2413.c/.h` (ok. 400 KB stałych tablic tylko na czas utworu albo liczone na bieżąco), `Nes_Vrc7_Apu.cpp`, `Vgm_Emu_Impl.cpp`, `Gb_Cpu.cpp/.h`, `Gbs_Emu.cpp` (uszkodzone pliki), `Vgm_Emu.cpp` (układ FM liczony kawałkami po 8 ms zamiast 33 ms; `VGM_FM_FRAME` w `gmeLibrary.cpp` musi mieć tę samą wartość), `Gme_File.cpp/.h` (`load_mem()`).
- Czas utworu: z pliku (SPC, VGM; pętla VGM dwa razy), bez niego 3 minuty; ostatnie 5 s wyciszane, gdy utwór się zapętla. SPC gra w 32 kHz, reszta w 44,1 kHz.

**Zmierzone na PC:** bez wycieków; skoki co do próbki (8 plików); zgodność obwiedni z ffmpeg 0,70–1,00 (SPC 0,95 i 0,99 po wyrównaniu tempa: ffmpeg gra SPC o 0,23 % za szybko, my dobrze). Uszkodzone pliki: 4 błędy znalezione i poprawione (GBS: licznik programu ponad 16 bitów; VGM: polecenie do układu spoza nagłówka; VGM: zegar 0 z bitem „dwa układy”; GBS: stos ustawiony na rejestry dźwięku dawał `assert`), po ostatniej poprawce 1548 plików bez błędu. SID po przeniesieniu na klasę wspólną: dźwięk identyczny (15 z 15 plików), poza krótszym końcem dwóch plików z długą ciszą (Antipop 48,7 s, Arkanoid 150 s; muzyka tam już nie wraca). RAM utworu do ok. 550 KB.

**KOLEJNOŚĆ NA 2027-01-01 (użytkownik 2026-12-31): najpierw punkt 1 (SD-2: zgoda na diff, zmiana, testy), potem punkt 9 (sprzęt diod LED).** Do sprawdzenia styków diod nie wyłączać radia i nie resetować ESP32; wgranie samego STM32 zasilania diod nie odcina. Potem reszta listy.

**DO SPRAWDZENIA, po kolei:**
1. **SD-2** (wyjaśnienie prostymi słowami i gotowy diff: `KONTEKST_ZNANE_BUGI.md`, SD-2) – poprawka `SD_abortTransfer()` po zgodzie użytkownika na diff, potem `python otwieranie.py 66,3 0.02 0.06 0.12 0.2 0.3` (gry, MOD i SID) i `wyjecie.py gpfr`. Bez poprawki ten test zatrzymuje granie do resetu; `taski.py` pokazuje wtedy `mediaDetect` w `SD_FindSCR`.
2. NSF z dodatkowymi układami (VRC6, VRC7, Namco, MMC5, FME7): brak plików testowych, sprawdzony tylko FDS.
3. Wykonane 2026-12-31, nie powtarzać: obciążenie, klawisze, koniec, wznowienie, źródła, wyjęcie karty w graniu, pauzie, FF i FR, wycieki, uszkodzone i za duże pliki, kompilacja bez bibliotek; wyniki w tabeli E (9.12).
6. Wykonane 2026-12-31, nie powtarzać: stare formaty po dodaniu retro (`obciaz.py 0 8`, `obciaz.py 8 15`): 15 plików, braków 0, obciążenie jak wcześniej albo o 1–5 punktów większe (APE 56 %, Opus 44 %, TTA 42 %, MIDI 41 %, MP3 25 %).
7. Wykonane 2026-12-31: `Testy4` na radiu bez braków (HE-AAC v2 14–18 %, stratny WavPack 38–44 %).
8. **Raport** dla użytkownika z tabelą i listą błędów niepoprawionych.
9. **LED-y: SPRAWDZENIE SPRZĘTU PRZEZ UŻYTKOWNIKA 2027-01-01.** Błąd złapany kamerą 2026-12-31 (LED-1 w `KONTEKST_ZNANE_BUGI.md`): ESP32 wysyła dobre ramki i GPIO16 się przełącza, a diody zamarły na starym obrazie (led1 zgaszona, dwie skrajne diody paska żółte, led3 zielona) i nie przyjmują nowych kolorów. Program w tym zdarzeniu wykluczony. Kolory, czasy impulsów, źródła, korektor i utrata łącza sprawdzone wcześniej: dobre. Po kolei:
   - **Jeśli diody nadal stoją na starym obrazie, nie wyłączać radia** (stan zniknie). Dociskać (plastikiem) i patrzeć, czy wrócą dobre kolory: 1) zworkę GPIO16 → DIN przy ESP32 i przy diodach; 2) złącze paska: dane i masa; 3) luty pierwszej diody paska (z prawej, obok led2 i led3). Miejsce, przy którym kolory wrócą, przelutować.
   - **Nic nie pomaga:** wyłączyć radio, wypiąć COM, miernikiem sprawdzić przejście GPIO16 → DIN pierwszej diody i masę ESP32 → masa paska. Przejście jest: podejrzana pierwsza dioda, wymienić.
   - **Nie zewrzeć +5 V z linią danych** (jest wprost na pinie ESP32). Przy zworce nie wlutowywać R43.
   - Potem Q3 / R42 / R43 = 1 kΩ zamiast zworki (LED-1, „DO ZROBIENIA”).
   - Po naprawie Claude: `espocd.sh`, adres `LOC` w `ledcam.py` od nowa, `ledstm.py`, `ledklaw.py`, **szybkie zmiany sygnałów po power off / on** (`ledszybko.py`, z włączonym `esplog.py`) i zdjęcie po włączeniu (`ledpower.py`).
   - Silnika i diod po power off z wpiętym COM nie obsługiwać w programie: w aucie nie ma COM (użytkownik 2026-12-31, „nie wiem czy jest sens”). Po takim wyłączeniu wystarczy zresetować oba układy (`reset_oba.py`).
10. **Cache I / D na samym końcu, krok po kroku razem z użytkownikiem.** Do tego czasu firmware bez cache. Potem zmierzyć ponownie MOD, SID i gry, K18 (Arkanoid) i K19 (cisza po skoku).
11. **Brak keep-alive i power off w trakcie grania – DO ZROBIENIA (użytkownik 2026-12-31).** Obsługa jest wspólna (`esp32Link`, menu, `audioFilesPlayer`), dekodery nic o łączu nie wiedzą. Wystarczy po jednym pliku: MP3, MOD, SID, gra. Z kodu wynika (na radiu przy graniu z SD niesprawdzone):
   - **Brak odpowiedzi ok. 5 s → łącze DOWN:** plik gra dalej, RAM utworu zostaje; klawisze i diody z ESP32 nie działają. Gdy karta zostanie w tym czasie wyjęta i włożona, granie czeka na powrót łącza (`i2sOn()`). Test: zatrzymać ESP32 na 10–15 s, sprawdzić dźwięk, braki i log.
   - **Łącze wraca → `ReturnInit`:** diody i klawisze odtworzone, BT OFF wysłane, ten sam utwór bez przerwy, drugi `audioFilesPlayer` nie powstaje, wolna pamięć bez zmian.
   - **DOWN 30 s:** Debug tylko loguje i gra dalej; Release robi `radioPowerOff()` → `DestroyInit` → zwolnienie RAM utworu. Sprawdzić w Release (użytkownik przy radiu) oraz zwykły power off w trakcie grania: utwór zajmuje potem 0 KB, piny I2S w high-Z.
   - Zatrzymanie STM32 na ponad 5 s: osobny test, punkt 5 w „Testy HW do zrobienia z użytkownikiem” (`ReturnInit` po powrocie keep-alive).
12. Na końcu pracy wyłączyć radio (najpierw LED-y). Audyt dwoma agentami dopiero, gdy użytkownik uzna kodeki za skończone.

**Pliki gier, które się nie otwierają (ograniczenia, nie szukać błędu):** `02 demo bgm.vgm/.vgz` (656 KB po rozpakowaniu, razem ok. 860 KB) i `02 opening theme.vgz` (1 MB) – brak RAM; `legend of zelda 2 (fds).nsf` – program pod adresem `$6000`, którego biblioteka nie przyjmuje. (`alfred's adventure.gbs` gra; wcześniejszy zapis, że nie, był błędem testu na PC: ścieżka z apostrofem.)

**Numery katalogów na karcie (2026-12-31):** 57 WAVPACK_stratny, 58 MOD, 59 XM, 60 S3M, 61 IT, 62 ROZMIAR, 63 SID, 64 NSF, 65 SPC, 66 GBS, 67 VGM, 68 WLASNE, 69 ZLE, 70 Święta. W skryptach `d,f` = zagraj plik PO tym numerze, `d-1,99` = pierwszy z katalogu d; w `wyciek.py` `d,f` = sam plik. Skrypty radia tylko pojedynczo (jeden port COM5). Gdy przerwany skrypt zostawi radio na innym źródle: `nasd.py`.

**Ustalenia użytkownika z 2026-12-31:** co jakiś czas pokazywać tabelę: kodek / napisany / PC / radio / commit / błędy; plik niemieszczący się w pamięci to obsługa błędu, nie bug (K16), K17 zostaje jako ograniczenie sprzętu. Zgody z tego pliku i z `CLAUDE.md` obowiązują dalej.

**Przy zmianie konta:** `CLAUDE.md` projektu jest w repo. Tylko na tym komputerze są: globalny `C:\Users\dbank\.claude\CLAUDE.md`, notatki Claude w `C:\Users\dbank\.claude\projects\D-------GitHUB-repositories-MustangRadio-develepementVersion\memory\`, plan `C:\Users\dbank\.claude\plans\427b1313-3002-4936-9b4a-ba3043c13f10-drafts\plan-for-review.md` oraz narzędzia i pliki testowe na dysku D:.

#### STAN 2026-12-31: kodeki napisane i sprawdzone, dalej potrzebny użytkownik
Grają: MP3 / MP2 / MP1, WAV / AIFF / W64, FLAC, OGG Vorbis, Opus, Speex, AAC, M4A / MP4 (AAC i ALAC, także w kawałkach), MIDI (`.mid`, `.rmi`), WavPack, Musepack, TTA, APE, WMA v1 i v2, moduły MOD / XM / S3M / IT, SID. Wyniki: tabela E w 9.12. Błędy i ograniczenia: KODEKI-1 w `KONTEKST_ZNANE_BUGI.md` (K1–K20). Gałąź `praca_nad_usb`.

##### DO CZEGO POTRZEBNY JEST UŻYTKOWNIK (przypomnieć na początku sesji)
1. **Cache NA KONIEC prac (użytkownik 2026-12-31): najpierw pozostałe punkty tej listy.** **Decyduje użytkownik i włącza go razem z Claude, KROK PO KROKU, żeby się tego nauczyć (użytkownik 2026-12-31).** Claude sam go nie wprowadza (ani w kodzie, ani w CubeMX); wolno tylko mierzyć obciążenie na próbę przez debugger (`cache_i.py`, `cache_d.py`, do resetu). Przy każdym kroku wyjaśnić, co i po co. Kolejność: **I-Cache w CubeMX** (Cortex_M7 → CPU ICache), wygenerować kod, na razie BEZ D-Cache. Potem Claude: `git diff`, kompilacja, wgranie, testy, commit; następnie tak samo D-Cache. Plan: 9.8.
2. **Karta:** `Testy4`, `Testy5` i katalog „Święta” są już na karcie; wyjmować jej nie trzeba. `Testy4` sprawdzone.
3. **Prawdziwe wyjęcie karty** w graniu, pauzie i przewijaniu (9.9), najważniejsze: MIDI, WMA, M4A, APE. Udawane debuggerem 2026-12-31 działa na wszystkich formatach. Także: wyjęcie w trakcie skanu, inna karta, karta bez muzyki (led3 czerwony / zielony na zmianę).
4. **Słuch:** po jednym prawdziwym utworze z nowych kodeków; 10 min słuchania: trzaski w utworze, przy zmianie pliku, pauzie i przewijaniu; czy skok 3 s jest wygodny.
5. **Telefon na BT** (ESP32 z poprawką z 2026-12-30): led3, BUT2 / BUT4, korektor nie steruje telefonem, SD ↔ BT 3 razy, kilkanaście minut grania bez rozłączenia. Power off w środku utworu, reszta stanów led3.
6. **Długi Musepack SV7** (wznowienie w środku może trwać kilka sekund, KODEKI-1): brak pliku. Koder: `mppenc 1.16` w `musepack_windows_sv7.zip` ze strony musepack.net; uruchomienie pobranego programu wymaga zgody użytkownika.
7. **Decyzje:** czy APE zostaje (propozycja: zostaje, pomijać tylko Insane, z logiem); muzyka retro – **tak, wszystko** (użytkownik 2026-12-31): MOD / XM / S3M / IT i SID (zrobione), gry NSF, SPC, GBS, VGM (zrobione); po nich LED-y z kamerą (PWR-1 w `KONTEKST_ZNANE_BUGI.md`), na końcu cache I / D razem z użytkownikiem; czy zmiany w `.cproject` (ścieżki i wykluczenia bibliotek) mogą zostać.
8. **Pytania o sprzęt:** czy zworka GPIO16 → diody jest zdjęta i czy R43 = 1 kΩ (LED-1); nowy kabel micro USB do ST-LINK (obserwacja resetów w `KONTEKST_ZNANE_BUGI.md`).
9. Pozostałe testy sprzętu: „Testy HW do zrobienia z użytkownikiem” niżej. Nie kręcić VOL (`assert`).

Do testów na radiu: radio włączone, ST-LINK i COM5 podłączone, PuTTY na COM5 zamknięte, karta w radiu, mikrofon przy głośniku.

##### Zasady pracy nad kodekami
- **Samodzielność Claude (użytkownik 2026-12-30):** kodeki i błędy kodeków pisze, sprawdza, wgrywa, commituje i wypycha sam. Każda inna zmiana kodu (także `device_audioFilesPlayer.cpp/.h`): diff z numerami linii i czekanie na zgodę. Do gita zawsze wszystkie zmiany, bez muzyki i sekretów.
- **Przed poprawianiem kodu graphify** (użytkownik 2026-12-31): `graphify update .` w `02_Firmware`, potem `graphify explain`, potem czytać sam plik.
- Znaleziony błąd od razu do `KONTEKST_ZNANE_BUGI.md` (plik, metoda, objaw, poważność, naprawa); po naprawie i teście wpis usunąć w tym samym commicie. Nieudaną próbę też zapisać.
- **NIE SPRAWDZAĆ PONOWNIE działających formatów i plików (użytkownik 2026-12-30).** Powtórzyć tylko, gdy:
  - zmienił się kod wspólny (`device_audioFilesPlayer`, `decoderSwitch`, `_decoderFile`, `_decoderTimeline`, `_oggContainer`, nośnik, bufory) – po jednym pliku z formatów, których dotyczy;
  - włączono I-Cache albo D-Cache (9.8), zmieniono kompilator lub jego opcje, przeniesiono stałe kodeków do QSPI;
  - jest zgłoszony błąd albo polecenie użytkownika.
- **Redundantnych kodeków nie ma, żadnego nie usuwamy (użytkownik 2026-12-30).** Nie wracać do tematu.
- **`README.md` repo:** aktualizować po każdym nowym lub usuniętym kodeku i na koniec prac (funkcje, klawisze, formaty, licencje, USB, ograniczenia, data).

##### Co sprawdzono bez użytkownika (2026-12-30 i 31): NIE POWTARZAĆ, także po dodaniu muzyki retro (użytkownik 2026-12-31)
Firmware bez cache, klawisze udawane debuggerem. „Każdy format” = MP3, AAC, HE-AAC, M4A, ALAC, WAV, AIFF, FLAC, OGG, Opus, Speex, MIDI, WavPack, Musepack, TTA, APE, WMA.

| Test | Zakres | Wynik | Skrypt |
|---|---|---|---|
| Granie i obciążenie | każdy format; `Testy2` (18 plików: APE 1000–5000, 96 kHz / 24 bit, zmiana częstotliwości w pliku), `Testy3` (21 plików) | gra; rwie się tylko APE Extra High i Insane oraz TTA 96 kHz (K3, K4) | `obciaz.py`, `hz.py` |
| FF, FR, początek, poprzedni, następny, pauza | każdy format i nowe pliki `Testy3` | dobrze; w WMA 1–2 braki na skok (K13) | `klawisze.sh`, `klawisze4.sh` |
| Naturalny koniec pliku | pliki `Testy3`, także WMA 413 s | rusza następny | `koniec2.py`, `dlugo.py` |
| Powrót z innych źródeł | każdy format | ten sam plik i miejsce, 0 braków; bardzo krótki MIDI od początku (K10) | `wznow.py`, `wznow2.py` |
| Losowo; sterta po wielu plikach | 8 przejść; dwie rundy 6 plików | dobrze, sterta nie rośnie | `losowo.py`, `mem.py` |
| Udawane wyjęcie karty: granie, pauza, FF, FR | każdy format | dobrze | `wyjecie.py` |
| Długie granie | WMA i M4A po 7 min bez cache; 1 h z cache na próbę | 0 braków | `dlugo.py` |
| Zgodność dźwięku | na PC z `ffmpeg` (tabela E w 9.12); na radiu ton 1000 Hz mikrofonem (WMA, AAC, ALAC) i bufor I2S (6 plików) | zgodne | `pc/cmp.py`, `tone.py`, `pcmcor.py` |
| Uszkodzone pliki (PC) | wszystkie kodeki, ostatnio 2400 plików | 0 błędów pamięci i zawieszeń | `pc/fuzz.py` |

**Po dodaniu MOD, SID i innych retro wystarczy:**
- pełne testy z tabeli tylko dla NOWYCH formatów;
- dla starych formatów jeden przebieg `obciaz.py` (ok. 2 min, po jednym pliku), bo nowy kodek zmienia wspólne rozpoznawanie plików (`decoderSwitch`);
- więcej ze starych tylko w przypadkach z „NIE SPRAWDZAĆ PONOWNIE” wyżej, np. gdy dla retro zmieni się `device_audioFilesPlayer` albo sposób przydzielania pamięci na plik.

Tego nie obejmuje tabela, nadal do zrobienia: lista „DO CZEGO POTRZEBNY JEST UŻYTKOWNIK” wyżej. Po włączeniu cache testy powtórzyć według 9.8.

Szczegóły:
- **Udawane wyjęcie karty** (`wyjecie.py`: granie, pauza, FF, FR; 18 plików, wszystkie formaty): cisza i piny w high-Z, po powrocie karty skan i granie od pierwszego pliku, pamięć bez zmian. Znaleziony przy tym błąd MIDI jest poprawiony (KODEKI-1).
- **Długie granie 2026-12-31, bez braków, pamięć bez zmian:** bez cache 7 min WMA (obciążenie do 19 %) i 7 min M4A w kawałkach (do 17 %); z I-Cache i D-Cache na próbę przez debugger 1 h, 25 plików (do 23 %), co ok. 10 min przejście VOL przez wszystkie źródła i powrót w to samo miejsce (5 z 5), łącze z ESP32 bez zerwania. Bez wyjmowania karty, więc nie zastępuje testów po włączeniu cache w CubeMX (9.8).
- **Obciążenie wszystkich formatów** bez cache, z I-Cache i z oboma: tabela „POMIAR” w KODEKI-1 (`KONTEKST_ZNANE_BUGI.md`), skrypt `obciaz.py`. Firmware zostaje bez cache (użytkownik 2026-12-31).

**Narzędzia i pliki poza repo (dysk D:):**
- `D:\MustangRadio_narzedzia_testowe_2026-12-30\` – skrypty Claude, uruchamiać w tym katalogu z Git Bash. Najpierw `build.sh` (kompilacja), `flash.sh` (wgranie STM32), `cleanchk.sh <biblioteka>` (Clean bez biblioteki i z nią; na chwilę przenosi jej katalog; wtedy nie uruchamiać skryptów radia). Radio przez ST-LINK i COM5 (PuTTY na COM5 zamknięte): `radio.py WZORZEC SEK d,f RAZEM` (gra pliki po kolei: braki, obciążenie), `ops.py WZORZEC d,f` (FF, FR, następny, poprzedni, pauza), `endlog.py d,f SEK` (stos), `mem.py d,f` (sterta), `pcmchk.py WZORZEC d,f wzorzec.raw` (porównuje bufor I2S z dźwiękiem z `ffmpeg`), `prof.py` (gdzie idzie czas procesora), `hz.py d,f WZORZEC S1 [S2]` (przejście przez zmianę częstotliwości; S = sekunda tuż przed zmianą), `klawisze.sh` (`ops.py` na każdym formacie), `wyjecie.py TRYBY d,f:WZORZEC` (udaje wyjęcie karty; g = granie, p = pauza, f = FF, r = FR), `koniec2.py d,f:DŁUGOŚĆ` (naturalny koniec pliku), `dlugo.py d,f SEKUND [CO_ILE_S]` (długie granie, ze zmianą źródeł), `losowo.py`, `startczas.py` (czas startu), `cofanie.py` i `skok1.py` (braki po FF / FR), `cisza.py` (kiedy po wyjęciu karty milknie dźwięk), `cache_i.py`, potem `cache_d.py` (cache na próbę do resetu), `reset.py` (reset i pauza), `wznow.py d,f:OPIS ...` (VOL przez wszystkie źródła i powrót do tego samego miejsca), `pcmcor.py d,f wzorzec.raw` (jak `pcmchk.py`, ale z dopuszczeniem różnicy ±1 – dekodery zmiennoprzecinkowe), `koniec.py d,f SEKUNDY` (naturalny koniec pliku, następny plik, losowo, stos). `d,f` = numer katalogu i pliku, PO którym zacząć; numery wypisuje `radio.py`, po dodaniu `Testy2` mogą być inne.
- W podkatalogu `pc\`: `b.sh` (dekodery radia jako `host.exe` z AddressSanitizerem; `ONLY='wzorzec' ./b.sh` kompiluje tylko pasujące pliki), `cmp.py` (zgodność z `ffmpeg`), `seek9.py` (skoki), `fuzz.py N SEK pliki` (uszkodzone pliki; „kod 0x2” = plik zniknął z dysku, prawdopodobnie Bitdefender), `apeszum.py` (uszkodzone ramki APE), `ps04.py` (HE-AAC v2 wobec `ffmpeg`), `b32.sh` (wersja 32-bitowa `host32.exe`, potrzebna do HE-AAC v2; `HOST=...`). `apesdk\mac.exe` – koder APE.
- `D:\MustangRadio_SD_do_dogrania_2026-12-30\` – oryginał `Testy2`; `D:\MustangRadio_SD_do_dogrania_2026-12-31\` – `Testy3` (na karcie) i `Testy4` (jeszcze nie); `D:\MustangRadio_SD_kopia_2026-12-29\` – kopia karty sprzed `Testy2`.

#### ZARAZ PO ZAKOŃCZENIU KODEKÓW (użytkownik 2026-12-30) – przed wszystkim innym
1. **Przejrzeć z użytkownikiem pliki i diffy tego, co Claude napisał samodzielnie (kodeki audio):** lista plików dodanych i zmienionych (`git diff --name-status 36ea69b2..HEAD`), a dla zmienionych pełny diff (`git diff 36ea69b2..HEAD -- <plik>`). `36ea69b2` = stan sprzed kodeków.
2. **Przejrzeć z użytkownikiem znane bugi:** co nie wyszło i co nie działa – `KONTEKST_ZNANE_BUGI.md` (KODEKI-1) i „Do powrotu” w 9.12.

#### PO ZAKOŃCZENIU WSZYSTKICH KODEKÓW – ZADANIA KOŃCOWE (użytkownik 2026-12-30)
Robić dopiero, gdy użytkownik uzna kodeki za skończone (także po decyzji o Amidze / SID / grach).
- **A. Raport dla użytkownika:** jakie są znane bugi i jakich funkcji nie ma, z poważnością i oceną, czy da się naprawić (punkt startu: KODEKI-1, tabela K1–K15).
- **B. Audyt kodu** (niżej): wycieki pamięci, niepotrzebne zmienne, wyścigi, błędy.
- **C. Sprawdzić, czy wszystkie funkcje odtwarzacza są przetestowane na każdym kodeku,** i uzupełnić tylko braki (tego, co już zaliczone, nie powtarzać). Tabela kodek × funkcja: granie, pauza, następny, poprzedni, początek utworu, FF, FR, losowo, automatyczne przejście do następnego pliku, powrót z innego źródła, wyjęcie karty (granie, pauza, przewijanie), uszkodzony plik, fizyczne klawisze, słuch. Stan na dziś: „Co sprawdzono” na początku 9.0.

**B. Audyt – 2 agenty** (użytkownik; tylko czytają kod, każdy bez wiedzy o wynikach drugiego): (1) wycieki pamięci i błędy, (2) wyścigi i niepotrzebne zmienne. Każde znalezisko Claude sprawdza sam w kodzie, zanim trafi na listę.
Zakres: odtwarzacz (`device_audioFilesPlayer*`, `device_fatfs`, `device_sd`, `device_usb`, `CircularBuffer`) i wszystkie nasze klasy w `device_audioFilesPlayer_codecs/`. Przeglądy z 9.11 były PRZED kodekami, więc klas kodeków nie obejmują.
1. **Wycieki pamięci:** każde `new` / `malloc` i każde otwarcie biblioteki ma swoje zwolnienie na KAŻDEJ drodze (zły nagłówek, brak pamięci w połowie konstruktora, uszkodzony plik, wyjście z menu, wyjęcie karty); zamykany drugi uchwyt pliku (`_decoderFile`). Potwierdzić pomiarem: sterta newlib i FreeRTOS przed i po 20 plikach każdego formatu, plikach uszkodzonych i 20 przejściach SD ↔ BT (`mem.py`, D14).
2. **Niepotrzebne zmienne, pola, parametry i metody:** takie, których wartość jest już gdzie indziej, i nieużywane. Punkt startu: lista „Zbędne i zdublowane” w 9.11, dopisać do niej kodeki. Szukać też kodu powtórzonego między kodekami.
3. **Wyścigi:** każde pole używane przez więcej niż jeden task albo przerwanie (menu, `audioDecode`, `fileRead`, `mediaDetect`, skan, przerwania DMA, parser ESP32): kto pisze, kto czyta, czy jest blokada, semafor albo `volatile`. Szczególnie: `workingVariables`, `nowPlaying`, `resume`, `stm32I2sPinsState`, `audioPlayRandom`, wspólny `readBuffer` w `_decoderFile`, kolejność blokad (zakleszczenia).
4. **Błędy:** przepełnienia, złe granice, brak sprawdzenia wyniku, zachowanie na końcu pliku i po skoku.

Wynik: lista z plikiem, linią, skutkiem i poważnością (W / Ś / N) → błędy kodeków Claude poprawia sam, pozostałe zmiany: diff i zgoda użytkownika. Po poprawkach powtórzyć testy klawiszy i powrotu (`klawisze.sh`, `wznow.py`).

#### Kolejność prac (użytkownik 2026-12-29)
1. **Dokończyć testy ręczne** na obecnej wersji: lista na początku 9.0.
2. **I-Cache**, test i pomiar, commit; potem **D-Cache**, test i pomiar, commit – 9.8. Nigdy oba naraz.
3. Przegląd led3 (9.2 B „DO ZROBIENIA”).
4. Wspólne menu SD / USB i granie z USB (gdy będzie przewód).

**ZARAZ PO TESTACH RĘCZNYCH (pkt 1), przed I-Cache (użytkownik 2026-12-30) – PRZYPOMNIEĆ UŻYTKOWNIKOWI:** na płytce HMI zrobić przesuwnik poziomu dla diod WS2812B (czasem pokazują złe kolory): zdjąć zworkę GPIO16 → diody, wlutować Q3 = BSS138, R42 = 10 kΩ, **R43 = 1 kΩ** (na schemacie, płytce i w BOM jest 10 kΩ). **UWAGA: przy zworce GPIO16 → diody NIE wlutowywać R43** – podałby +5 V na pin ESP32. Podprojekt `01 Hardware - developement/03b ESP32 bluetooth & HMI/`, `esp32 bluetooth.kicad_sch`. Opis: LED-1 w `KONTEKST_ZNANE_BUGI.md`.

Osobny wątek: zapis punktu wznowienia do NVS przy power off (9.2 A).

#### Zasady i przypomnienia
- **USB: NIETESTOWANE** – użytkownik nie ma przewodu. Testy pendrive'a zrobić dopiero, gdy dojdziemy do odtwarzania z USB (przypomnieć wtedy).
- **Kod odtwarzacza piszemy dalej na karcie SD** (radio startuje na SD: `switchToAudioDevice(6, true)`).
- **PRZYPOMNIEĆ UŻYTKOWNIKOWI, GDY ODTWARZACZ NIE GRA: sprawdzić, czy I2S STM32 jest fizycznie podłączone** (PA5 / PA4 / PA7 → złącze I2S3 płytki TDA741x, rezystory R16–R18; sekcja 2).
- **Po każdym generowaniu z CubeMX, przed wgraniem:** sprawdzić, że w `main()` nie ma wywołania `MX_I2S1_Init()` („Do Not Generate Function Call”) – woła je tylko `audioFilesPlayer::i2sOn()`; w `FATFS/Target/ffconf.h` jest `_CODE_PAGE 852`.

#### Odtwarzacz MP3 – postęp (gra na radiu)
- **Bufory DMA** (także USB) są w `RAM_DMA` (62 176 z 65 536 B). Opis przebiegu: konstruktor `audioFilesPlayer`. Co gra teraz: `radioStruct.audioDevices.mp3Player.nowPlaying`.
- **Menu USB (użytkownik 2026-12-29):** `menu_radioMenu_audio_usb.cpp` NIE rozwijać. Po dokończeniu `menu_radioMenu_audio_sd.cpp` zrobić jeden wspólny plik `menu_radioMenu_audio_sd_usb.h/.cpp`, z warunkowym wyborem danych zależnie od nośnika (kolor led1, `pStorage[]`, enum, tekst logów). Wejście do USB zeruje dziś `isPlayError` i `audioPlayRandom` w `radioMenuAudioUsb_Init()` – przejmie to konstruktor odtwarzacza.
- **Formaty tylko w dekoderze (użytkownik 2026-12-29):** `audioFilesPlayer` nie zna formatów. Nowy kodek zmienia tylko `device_audioFilesPlayer_decoderSwitch.h/.cpp` (biblioteka, `extension[]`, `audioFormat_t`, `getFormatInfo()`, `detectFormat()`, `createDecoder()`) i dodaje własne `device_audioFilesPlayer_<kodek>.h/.cpp` w podkatalogu kodeka (9.12 „Struktura katalogów”). Klasa bazowa: `audioFilesPlayerDecoderSwitch`. Wyjątek: formaty nieczytane po kolei (M4A – tabele na końcu pliku, MOD / SID – cały plik w RAM) wymagają rozszerzenia wspólnego interfejsu.
- **Dozwolone operacje formatu:** pola `canPause`, `canSeekForward`, `canSeekBackward` w tabeli `getFormatInfo()`; klawisz niedozwolonej operacji nic nie robi (log). Przy każdym nowym kodeku sprawdzić w źródle biblioteki, co umie (SID: raczej bez przewijania).
- **ZASADA dla KAŻDEGO kodeka (użytkownik 2026-12-29) – kompilacja warunkowa:** usunięcie biblioteki z dysku (np. problem z licencją) nie może psuć kompilacji; dany format po prostu znika z programu.
  - `device_audioFilesPlayer_decoderSwitch.h`: `#if __has_include("…biblioteka….h")` → `#include` biblioteki i `#define AUDIO_CODEC_MP3` (**format** jest dostępny). Druga biblioteka tego samego formatu = `#elif` w tym samym bloku: na dysku obie → działa pierwsza, druga się nie kompiluje.
  - `#ifdef AUDIO_CODEC_MP3` (format): wpis na liście rozszerzeń. `#ifdef MINIMP3_H` (strażnik nagłówka **biblioteki**): cały plik klasy dekodera i tworzenie dekodera w `createDecoder()`. Wartość w `audioFormat_t` i `case` zostają zawsze.
  - Każdy kodek sprawdzić w obu wariantach: z biblioteką i bez niej. Po usunięciu katalogu biblioteki zrobić czystą kompilację (Clean).
- **I2S przełącza tylko `audioDecodeTask`;** bez odpytywania: śpi na semaforze `fatfsMedia::wakePlayer()` (daje go task skanu, parser stanu pinów ESP32, `ReturnInit`, `stopTasks()`; klawisze – ten sam semafor).
- **`NDEBUG` w Release (odłożone do przygotowania wersji Release):** najpierw przejrzeć wszystkie `assert`, czy nie wykonują potrzebnej operacji.

#### Testy HW do zrobienia z użytkownikiem (przypomnieć na początku sesji)

0. **Odtwarzacz SD, telefon BT, korektor: lista na początku 9.0.**
1. **Nieudany Init** (zasada: `KONTEKST_I2C.md` sekcja 0 pkt 20): wymusić debuggerem brak pamięci (`pAudioFilesPlayer` / `pEsp32BtControl` = `nullptr` po `new`). Debug: log i zatrzymanie na `assert`. Release – dopiero po dodaniu `NDEBUG`: led3 czerwona, radio zostaje w menu, pozostałe klawisze i przejście do następnego źródła działają, bez HardFault.
2. **Pendrive – ODŁOŻONE do etapu odtwarzania z USB** (brak przewodu): `USB: inserted` → `mounted` → `scanned`, wyjęcie → `no media`, ponowne włożenie kilka razy, wyjęcie w trakcie skanu, oba nośniki naraz, zapas stosu `usbScan`, led3; nie działa → 9.7.
3. **Telefon BT:** połącz → led3 zielony ciągły, rozłącz → miga czerwony/zielony; po przełączeniu VOL na BT dioda od razu wg stanu (razem z pkt 5 listy na początku 9.0).
4. **SDIO bez zewnętrznych rezystorów podciągających – MP3 z SD już gra, więc można robić; PRZYPOMNIEĆ użytkownikowi** (2026-12-25): wylutować fizyczne rezystory podciągające z linii SDIO (R25–R29, R31 – 9.7) i sprawdzić, czy karta nadal działa: detekcja, montowanie, skan, odtwarzanie, wyjęcie / ponowne włożenie. Wewnętrzne podciąganie STM32 jest już włączone na CMD i D0–D3 (`sdmmc.c`, `GPIO_PULLUP`), CLK bez podciągania. Gdy nie działa – wlutować z powrotem na CMD / D0–D3.
   - **WYMAGANE (użytkownik 2026-12-30): odczytać wszystkie pliki z karty i porównać sumy CRC32** z listą z PC (test D2, 9.10): przed wylutowaniem (punkt odniesienia) i po nim. Samo granie nie wystarcza: pojedyncze przekłamane bajty dekoder MP3 potrafi ukryć. Wynik dobry = dla każdego pliku ta sama suma i rozmiar, brak `TEST CRC32: ERROR`.
   - **Kod testu** jest w historii gita, usunięty w `a53eaebb` (`audioFilesPlayer::logFileCrc32()`, makro `TEST_FILE_CRC32`, wywołanie w `playFile()`). Odtworzyć: `git show a53eaebb -- 02_Firmware`, linie z `-` wkleić ręcznie w 3 pliki (`git apply -R` nie działa, bo `device_audioFilesPlayer.h` się zmienił; używane metody mają te same parametry – sprawdzone 2026-12-30), a po teście znowu usunąć. Liczy sumę przed graniem każdego pliku (cisza na ten czas), więc trzeba przejść przez wszystkie pliki.
   - **Lista z PC:** `D:/MustangRadio_SD_kopia_2026-12-29/lista_mp3_radio.csv` (35 plików `.mp3`, kolumna `crc32`), kopia w repo: `02_Firmware/02_STM32/testowe/lista_mp3_karta_testowa_crc32.csv`. Na karcie listy nie ma. **Po zakończeniu prac nad MP3 usunąć kopię z repo** (użytkownik 2026-12-30); oryginał na D: zostaje. Po zmianie zawartości karty zrobić nową.
5. **`ReturnInit` po zawieszeniu STM32 i powrocie keep-alive** (użytkownik 2026-12-26) – najpóźniej, gdy MP3 już gra; można sprawdzić wcześniej na BT. Zatrzymać STM32 debuggerem na ponad 5 s i wznowić (`resume`, bez resetu).
   - **Log ESP32:** `no KEEPALIVE from STM32` → DOWN, po wznowieniu `KEEPALIVE in link DOWN - no ACK, waiting for SYNC`. **Log STM32:** `KEEPALIVE_ACK missing (n/5)` → DOWN → SYNC → UP → `ESP32 link UP - ReturnInit of current device.` (~6 s od wznowienia).
   - **BT:** ESP32 przy DOWN wyłącza BT i ustawia I2S w high-Z; po UP `ReturnInit` ma włączyć BT ponownie: led3 wg stanu, telefon łączy się i gra, klawisze działają.
   - **SD (MP3):** diody i klawisze odtworzone, odtwarzacz gra dalej albo daje się wznowić; `ReturnInit` nie tworzy drugiego `audioFilesPlayer`; ESP32 nadal trzyma I2S w high-Z.

Zachowanie OCZEKIWANE, nie błąd: `resume` poza `serialNumber` puste (wypełni je odtwarzacz). Podgląd w debuggerze: `radioStruct.audioDevices.mp3Player.pStorage[0]` (USB) / `[1]` (SD).

#### Karta testowa SD „MUSTANG” – pliki (2026-12-27)
Karta 16 GB, FAT32, włożona do radia; kopia na D: (9.0 „Narzędzia”).
- `Muzyka/`, `Muzyka — kopia/` – pliki użytkownika; nazwa drugiego katalogu jest spoza ASCII.
- `Formaty/<FORMAT>/` – po 2 pliki na format. Bardzo krótkie (skrypt może ich nie złapać): `MP1/` 0,4 i 0,6 s, `W64/pcm16.w64` 1,7 s. `SPEEX/talk109.spx`: 27 min.
- Jeszcze nieobsługiwane, też w `Formaty/`: `MOD`, `XM`, `S3M`, `IT` (`bookworm.it` 2,3 MB – większy niż cały RAM, test „za duży plik”), `SID` (PSID v2).
- `Testy/` – pliki do testów 9.10 (15 katalogów i 35 plików `.mp3` razem z `Muzyka` i `Formaty/MP3`). `Testy2/` – 9.0.
- Pliki tylko do testów: licencje utworów niesprawdzone → nie dodawać do repo ani do produktu.

#### Zasady menu / led3 potrzebne przy dalszych pracach
- **Enum urządzeń** `radioDeviceEnumToName::radioDevice_t` (`uint16_t`; `menu_radioDeviceEnumToName.h/.cpp`): `NONE = 0`, SETUP 1–999, AUDIO od 1000, PERIPHERY od 2000, `RADIO_DEVICE_MAIN_MENU_ROOT = UINT16_MAX`. Nie rzutować na `uint8_t` (1005 → 237). Porównania po `enumVal`, NIGDY po adresie `pName`.
- **Pozycja ≠ urządzenie:** `inMenuNodeIndex` (od 1) = pozycja w menu, służy do przełączania; enum = tożsamość (led3, NVS). Klasy `myList` w tym zakresie nie ruszać.
- **Led3** – mechanizm niżej („Led3 – jak działa”). Najpierw ustalić stan → kolor, potem zgłaszać każdą zmianę stanu zmieniającą kolor.
- **Nieudany Init → led3 czerwona, zostajemy w menu:** wspólna zasada, `KONTEKST_I2C.md` sekcja 0 pkt 20. Dotyczy SD i USB: brak pamięci na odtwarzacz albo jego taski.
- Do decyzji: osobne kolory BT dla CONNECTING / DISCONNECTING / BT off (wymaga zgłaszania każdej zmiany w `device_audio_esp32bluetooth.cpp`). Funkcje led3 FM/DAB/AM/Aux/peryferia – puste.
- **Pola klas w strukturach (użytkownik 2026-12-29):** zmienne klasy nie leżą luzem w `private:`, tylko w nazwanych strukturach (`workingVariables`, `semaphores`…). Nowe pole dopisywać do pasującej struktury. Definicje enumów i struktur klasy leżą w osobnym pliku `Inc/SileliS_code/enums_structs/<plik klasy>_enums_structs.h` jako klasa `<Klasa>Types`, po której właściwa klasa dziedziczy (`audioFilesPlayer::audioFilesMedia` działa jak dotąd). Zrobione we wszystkich klasach STM32 z typami w środku (11); NIE dotyczy ESP32 (na razie zostaje bez zmian) ani kodu współdzielonego (`main/common`). Nowy format audio: `audioFormat_t` dopisywać w `device_audioFilesPlayer_decoderSwitch_enums_structs.h`.
- **Komentarze w `.h` (użytkownik 2026-12-29, obowiązuje przez całe kodowanie):** w plikach `Inc/SileliS_code` komentarze za kodem zaczynają się w jednej kolumnie w całym pliku (tabulatory po 4, najdalej kolumna 72); dłuższe niż ok. 150 znaków łamać do linii niżej w tej samej kolumnie; gdy sam kod sięga dalej niż kolumna, komentarz w linii pod nim.
- **Dokumentacja (użytkownik):** pełna (`@brief` / PO CO / `@param` / `@return` / `@note`) w .c/.cpp, w .h krótkie komentarze; jedna funkcja zamiast pod-funkcji / szablonów.
- **Build:** STM32 wymaga GNU++17 (ustawione w `.cproject`, CubeMX tej opcji nie ma) – przy błędzie `undefined reference to ...audioFilesPlayerDecoderSwitch::extension` sprawdzić to ustawienie.

#### Led3 – jak działa
Pełny opis i zasady: komentarz `parserFunction::led3RefreshToRadioMenu()` (`comunication_esp32i2cComunicationDriver.cpp`); kolory: makra `COLOR_MEDIA_…` (`device_ledsController.h`).
- W skrócie: task zapisuje stan SWOJEGO urządzenia i woła `led3RefreshToRadioMenu(swój enum)`; kolor ustawia TYLKO `xxx_Led3Refresh()` aktywnego urządzenia, w tasku menu.
- Koloru nie przekazywać w kolejce: po przełączeniu urządzenia trafiłby na cudzą diodę. Mutexu w guardzie nie dodawać (groziłby zakleszczeniem: ReturnInit → led3Refresh).
- Makro koloru ma jeden kolor (świeci ciągle) albo dwa (miga) → wybór przez `if / else`, nie `?:`.
- Słaby punkt: przy pełnej kolejce menu zgłoszenie przepada (log), kolor zostaje stary do następnego zgłoszenia / `ReturnInit`.

#### Zasady dostępu do nośnika – obowiązują odtwarzacz
- `lockIo()` / `unlockIo()` wokół KAŻDEGO pojedynczego wywołania FatFs (nie na cały plik); `lockIo()` = `false` → nośnika nie ma, FatFs nie wołać.
- Tasku, który używa FatFs, NIE usuwać ani nie wstrzymywać z zewnątrz (zajęta blokada wolumenu → inne taski czekają bez końca). Task sam zauważa polecenie stop, zamyka plik i kończy.
- Błąd `f_read` zgłosić przez `reportIoError()` → nośnik przechodzi w `ERROR` aż do wyjęcia. Dlatego **uszkodzonego pliku (błąd dekodera) tak NIE zgłaszać** – tylko log i następny plik.
- Zatrzymanie grania PRZED odmontowaniem (`clearData()`).
- Ograniczenie: zawieszony pendrive blokuje odczyt do 10 s na sektor, karta SD do 1 s (`SD_TIMEOUT`).

#### Do rozwiązania później
- **Start radia:** `menu_radioMenu.cpp:65` `switchToAudioDevice(6, true)` (SD) – wartość TYLKO testowa; docelowo ostatnie urządzenie audio z NVS jako enum (`KONTEKST_NVS_ZAPISYWANIE_USTAWIEN.md` pkt 6) → odszukanie pozycji węzła o tym enumie po stronie `radioMenu` (`myList` bez zmian). Wyczyszczona pamięć 0xFFFF = `MAIN_MENU_ROOT` → odczyt walidować `isAudio()`.
- **Menu konfiguracji przy pustym NVS ESP32** (użytkownik 2026-12-21): pozycje grupy SETUP (region FM, kalibracja wskazówki L/P, podświetlenie) tylko przy pierwszym uruchomieniu; po zapisie restart. `TIP_CAL_*` i `BACKLIGHT` są celowo w SETUP i PERIPHERY.
- **Zgłoszone, nieruszane:** literówka `menuFunction_swithPeripheryDeviceToAudioDevice`; stare komentarze `// = new myList(nodeName, execFunctionArraySize);` w `menu_myList.cpp:32, :48`; `device_StepperOptoPowerOFF.cpp` bez `<assert.h>`; komentarz „FM (indeks 1)” przy `menu_radioMenu.cpp:65` (6 = SD); `#warning` w `comunication_esp32i2cComunicationDriver`.

### 9.1 Stan CubeMX
- Ustawienia FatFs, SDMMC1, USB Host i I2S1: `Radio_main.ioc`. Karta SD bez pinu detekcji (PC5 wolny). VBUS gniazda USB – zasilanie na stałe z LDO zasilacza radia (brak sterowania pinem, `Drive_VBUS_HS` puste).

### 9.2 Architektura – dwie części
**A. Nośnik – stała część (obiekty statyczne, tworzone przy starcie radia)** – opis w `device_fatfs.h/.cpp`.
- Nawigacja po indeksie (katalog / plik). Nowe funkcje przez wspólne `walkAudioFiles()` – TA SAMA reguła pomijania co w skanie, inaczej indeksy się rozjadą. Dostęp dopiero od `MEDIA_STATE_SCANNED`.
- **Punkt wznowienia – ZASADA (decyzja użytkownika 2026-12-29, zastępuje ustalenia z 2026-12-22 / 27): karta siedzi w gnieździe → granie wraca do miejsca; wyjęcie karty zeruje punkt.** NVS: `KONTEKST_NVS_ZAPISYWANIE_USTAWIEN.md` pkt 7, 8.

| Zdarzenie | Punkt wznowienia |
|---|---|
| Przejście SD / USB → inne źródło (np. BT), nośnik zostaje | zapis do `resume` w `xxx_DestroyInit`, przed zakończeniem tasków odtwarzacza |
| Powrót na SD / USB, nośnik nie był wyjmowany | granie od tego pliku i miejsca |
| Power off z włożonym nośnikiem → power on | zapis do NVS, po włączeniu wznowienie |
| Wyjęcie nośnika (w trakcie grania, na pauzie, gdy gra inne źródło) | zerowany, bez zapisu |
| Ponowne włożenie, także tej samej karty | pusty – granie od początku |

  - Miejsce: istniejące `storageMedia::resume` w obiekcie nośnika (statyczny, przetrwa wyjście z menu; podgląd `radioStruct...pStorage[]`) – bez nowego pola w `radioMegaStruct`. Zerowanie przy wyjęciu jest w kodzie (`clearData()`).
  - Przed wznowieniem: plik istnieje i ma ten sam rozmiar; po power on także ten sam numer seryjny. Inaczej – od pierwszego pliku. Indeksy katalogu i pliku odszukać po ścieżce.
  - Powrót z innego źródła na SD: działa na radiu. NVS i USB: do zrobienia.
  - Zapis raz, na koniec grania na urządzeniu, nie na bieżąco (nie obciążać MCU). Czy to ten sam plik: numer karty + ścieżka + rozmiar, bez CRC32 i daty.
  - Wznowienie od MIEJSCA w utworze: przy zapisie odtwarzacz wpisuje `filePath` (katalog + nazwa), `fileOffset` (miejsce ramki, która GRA, nie `f_tell` – bufor pliku wyprzedza dźwięk nawet o ~2 s), `fileSize`. MP3/AAC: ponowna synchronizacja ramki, WAV: wyrównanie do bloku. `label` tylko do logów, nie do NVS.
  - Spójność pól `resume` (kilka tasków) – blokada, dodać razem z zapisem.

**B. Odtwarzacz – część dynamiczna (`audioFilesPlayer`)**
- Istnieje tylko w menu SD (docelowo też USB): powstaje w `Init`, znika w `DestroyInit`. Poza menu nic nie zostaje w pamięci; wyjątek: stałe bufory w `RAM_DMA`.
- **Klawisze (sprawdzone na radiu)** – bindowane w `ReturnInit`; BUT1 i BUT5 bez funkcji; szczegóły w komentarzach metod `audioFilesPlayer`:

| Klawisz | Działanie | Metoda |
|---|---|---|
| BUT3 krótko | pauza / graj; w pauzie na I2S idą zera, plik stoi, DMA i zegar pracują | `togglePause()` |
| BUT4 krótko | następny plik (losowo: wylosowany) | `playNextFile()` |
| BUT2 krótko | po 3 s grania (`RESTART_FILE_AFTER_S`, pauza się nie liczy) początek utworu; do 3 s poprzedni plik (losowo: wylosowany, bez historii) | `playPreviousFile()` |
| BUT4 długo | skok o 3 s w przód (`FFORWARD_FREWIND_STEP_TIME_S`) co 750 ms, między skokami słychać muzykę; za końcem następny plik i dalsze trzymanie przewija już ten następny | `fastForward()` |
| BUT2 długo | skok o 3 s w tył (naprawdę ok. 2,25 s); na początku utworu zostaje na jego początku | `fastRewind()` |
| BUT3 długo, po puszczeniu (`BUT3_LONG_RELEASED`) | losowo ↔ po kolei, od następnego pliku; led3 | `toggleRandom()` |

  - Metoda tylko zapisuje `workingVariables.command` (task menu), wykonuje `audioDecodeTask` przed następną ramką; nowy jednorazowy klawisz = nowa wartość w `playerCommand_t` i nowy `case` w `decodeFile()`. Zmiana pliku i przewijanie kończą pauzę.
  - **Wybór pliku – tylko `changeFile()`.** Po kolei: przez katalogi, po ostatnim pliku pierwszy i odwrotnie. Losowo: katalog z całej karty, potem plik w nim (pliki z małych katalogów grają częściej), nigdy ten sam dwa razy z rzędu. Uszkodzony plik: następny w tę samą stronę po kolei, także w trybie losowym.
  - `..._CURRENT_CORRUPTED` tylko w zmiennej lokalnej `audioDecodeTask`, nigdy w `workingVariables.command` (skasowałyby naciśnięty klawisz).
  - `audioPlayRandom` zerowany przy wejściu do urządzenia (konstruktor), nie przy powrocie z EQ / peryferiów; losowość w SD nie przechodzi na USB.
  - **DO ZROBIENIA: przegląd led3.** Sprawdzone 2026-12-29: `mediaScanTask` zgłasza led3 po każdej zmianie stanu nośnika, `setPlayError()` po błędzie zatrzymującym granie, `toggleRandom()` po zmianie trybu. Zostaje decyzja: gdy odtwarzacz czeka na high-Z z ESP32 (`i2sOn()` = false), jest cisza, a led3 zielona. Pomijania takich samych ramek diod nie robić – lecą tylko przy zdarzeniach (użytkownik).
  - **Pauzy led3 NIE sygnalizuje (użytkownik 2026-12-29):** kolor jak przy graniu, zależnie od trybu (losowo / po kolei).
  - **Ważność kolorów led3, taka sama w SD i USB (pierwszy pasujący wygrywa):** brak nośnika → błąd nośnika albo grania → brak plików audio → skan → gotowy losowo → gotowy po kolei. Błędy zawsze przed kolorami odtwarzania. Jest w kodzie; `COLOR_MEDIA_ERROR` = dziś `COLOR_MEDIA_NOT_CONNECTED`, w kodzie błędu używać tylko tej nazwy.
- **Kolejność grania:** plik po pliku w katalogu, potem następny katalog, po ostatnim od początku; albo losowo.
- **Logi odtwarzacza:** pełna kolejka logów wstrzymuje wywołującego do 700 ms (`PRINTF_FEED_TIMEOUT_MS`), w tasku dekodera groziłoby to przerwą w dźwięku – sprawdzić na radiu (`underruns` w logu).
- Odczyt może czekać (karta SD do 1 s, pendrive do 10 s) → przerwanie I2S samo wpisuje zera. Nagłe zero może pstryknąć → w razie potrzeby wyciszenie przez kilka ms.
- Pliki txt (odczyt / zapis) – na koniec, bez bufora audio.

### 9.3 Konfiguracja do zmiany / otwarte decyzje
- **I-Cache / D-Cache:** wyłączone; włączamy oba, po kolei, na koniec prac (użytkownik 2026-12-31) → 9.8.
- **Do pomiaru:** stos taska USB `USBH_PROCESS_STACK_SIZE` 2048 B (`uxTaskGetStackHighWaterMark`), sterta FreeRTOS 128 KB (`xPortGetMinimumEverFreeHeapSize`). `USB_OTG_HS.dma_enable` = ENABLE przy `Host_FS` (wbudowany PHY FS) – do sprawdzenia; gdy pendrive nie działa → wyłączyć jako pierwsze.
- **Do dodania w kodzie (USER CODE w `sd_diskio.c`, przetrwa regenerację CubeMX):**
  - `ENABLE_SCRATCH_BUFFER` (sekcja `enableScratchBuffer`) – IDMA SDMMC wymaga wyrównanych adresów, bufory FatFs nie muszą być wyrównane. USB ma to już w `usbh_diskio.c` (`scratch`).

### 9.5 Formaty – zasady i lista do decyzji
- **Dekoder wybierany po danych z pliku, NIE po rozszerzeniu (użytkownik 2026-12-26):** rozszerzenie służy tylko do skanu; format ustala `detectFormat()` za tagiem ID3v2. Format nieznany → log i następny plik.
- **Bez Rockboxa jako całości (GPL) i Helixa (RPSL):** część kodu ma być publikowana jako `.o`, a radio może być sprzedawane. Licencje: `KONTEKST_MONETYZACJA_PODPIS_Ed25519.md`.

**I2S i high-Z (sprawdzone na sprzęcie 2026-12-27: sinus 1000 / 500 Hz przy 48 kHz, przełączanie SD ↔ BT) – zostało do zrobienia:**
- **Przed BT On** sprawdzić, że `stm32I2sPinsState == STM32_I2S_PINS_HIGH_Z` (dodatkowa ochrona).
- **Testy:** power off z włączonym I2S; reset samego STM32, gdy telefon naprawdę gra przez BT (2026-12-27 reset był przy włączonym BT, ale telefon był już rozłączony).

**Zegar I2S – PLL2** (HSE 8 MHz, M = 1, P = 8). W CubeMX ustawione 48 kHz, sprawdzone na sprzęcie (zmierzone 1000,06 Hz dla tonu 1000 Hz); 44,1 kHz w kodzie (`i2sSetSampleRate()`), sprawdzone na radiu (9.10 D3).

| Częstotliwości plików | N | FRACN | Zegar I2S1 |
|---|---|---|---|
| 48 / 32 / 24 / 16 / 96 kHz | 49 | 1245 | 49,152 MHz |
| 44,1 / 22,05 / 88,2 kHz | 45 | 1298 | 45,1584 MHz |

- MCLK nie wyprowadzamy: sprawdzić, czy SCK w PCM5102 jest na masie. Sprawdzić w dokumentacji PCM5102, czy bez MCLK obsłuży 8 / 11,025 kHz i jaki BCK (32 / 64 × fs).

**Formaty do decyzji użytkownika** (gotowe: tabela E w 9.12):

| Format | Biblioteka | Licencja | Uwagi |
|---|---|---|---|
| MOD, XM, S3M, IT | libxmp | swobodna | cały plik w RAM |
| SID | cRSID | swobodna | cały plik w RAM |
| NSF, SPC, GBS, VGM, KSS, HES, AY, SAP | Game Music Emu | LGPL | pliki małe, w RAM; VGM można czytać kawałkami |
| AC3, ATRAC3, RealAudio (Cook), Shorten, DSD | FFmpeg | LGPL | |
| ADX, SMAF, VOX, SGC, VTX | nie znaleziono / nie szukano dokładnie | – | |

- **Wymagania każdej licencji (co wolno zamknąć w `.o`, co dołączyć): `KONTEKST_MONETYZACJA_PODPIS_Ed25519.md` pkt 4a** – przeczytać przed dodaniem biblioteki i przed podziałem na `.cpp` / `.o`.
- **Darmowy kod = obowiązek spełnienia jego licencji w kodzie, który trafia do repo (użytkownik 2026-12-26).** W TYM SAMYM commicie co biblioteka: plik licencji i nagłówki autorów bez zmian, wiersz w wykazie licencji; przy Apache 2.0 / FDK-AAC oznaczyć zmienione pliki. Biblioteki bez spełnionej licencji nie commitować.
- Przed dodaniem każdej biblioteki: przeczytać licencję w źródle i dopisać ją w `KONTEKST_MONETYZACJA_PODPIS_Ed25519.md` pkt 4.

**Formaty z gier (SID, SPC, NSF, GBS, HES, SGC, KSS, AY, VGM, MOD, SAP) – na sam koniec.** Dekoder wymaga CAŁEGO pliku w RAM. Szacunek z tablic w źródłach (nie zmierzony): SID ~260 KB, SPC ~130–200 KB, pozostałe zwykle mniej. Krucho przy dużych MOD (> 1 MB) i VGM (do kilku MB); VGZ po rozpakowaniu jest większy niż plik.

**Szacunki flash i RAM dla muzyki retro (2026-12-31; ocena Claude, NIE pomiar – przed decyzją skompilować bibliotekę i zmierzyć):**

| Format | Flash | Skąd dźwięk | RAM |
|---|---|---|---|
| MOD, XM, S3M, IT (libxmp) | ok. 50–150 KB, prawie sam kod | próbki w pliku | cały plik + stan dekodera |
| SID (cRSID) | ok. 20–50 KB | emulacja układu | ok. 260 KB |
| Gry: NSF, SPC, VGM i inne | ok. 100–300 KB za cały zestaw | emulacja układów | SPC ok. 130–200 KB, reszta zwykle mniej; do tego cały plik |

- **Flash wystarczy:** razem najwyżej ok. 0,5 MB; wolne (zmierzone 2026-12-31) 811 KB w Debug, 915 KB w Release. Dużych stałych danych, jak brzmienia MIDI (414 KB), raczej nie będzie, więc QSPI nie jest tu potrzebne.
- **Granicą jest RAM:** w testach 2026-12-31 sterta zajęta najwyżej 418 KB, wolne 389 KB. Pamięć zwolniona przez poprzedni kodek wraca do użycia, ale nie zawsze w jednym kawałku. Za duży plik trzeba pomijać z logiem (`bookworm.it`, 2,3 MB). QSPI nie pomoże: pliki są na karcie.
- **Czytanie kawałkami zamiast całego pliku (ocena Claude 2026-12-31, bez prób):** SID, NSF, SPC, GBS to programy dla dawnego procesora, muszą być całe, ale zwykle są małe (do ok. 100 KB). VGM to polecenia po kolei: zwykły bufor, w RAM tylko próbki z pliku; VGZ rozpakowywać w locie (okno 32 KB). MOD, XM, S3M, IT: nuty w RAM, a z próbek tylko używane; dopiero gdy to nie wystarczy, próbki doczytywać z karty blokami (przeróbka biblioteki, przy wielu kanałach karta może nie nadążyć).
- **DECYZJA (użytkownik 2026-12-31), gdy będziemy robić muzykę retro:** pamięć na utwór przydzielana dynamicznie według rozmiaru pliku; brak pamięci = plik się nie otwiera (log, następny plik; NIE `reportIoError()`, bo cały nośnik przeszedłby w `ERROR`). Taski tworzone w trakcie grania muszą mieć miejsce na stos: stosy są na osobnej stercie FreeRTOS (`ucHeap` 128 KB, wolne ok. 73 KB), a na zwykłe `new` / `malloc` innych tasków zostaje `RAM_RESERVE_FOR_RADIO`. Bufor `fileMemory` zostaje stały i napełnia pamięć utworu; MOD i podobne: osobny blok na nuty i na każdą próbkę.
- **WYMAGANIE (użytkownik 2026-12-31): pamięć utworu retro musi się zwolnić w KAŻDEJ sytuacji, bez wycieków:** koniec utworu, następny / poprzedni, wyjęcie karty (granie, pauza, przewijanie, samo otwieranie pliku), zmiana źródła w menu, power off, utrata łącza z ESP32, zły plik, brak pamięci w połowie otwierania. Rozwiązanie: wszystkie przydziały biblioteki idą przez wspólną listę bloków, a destruktor dekodera zwalnia całą listę. Test: po każdym z tych przypadków licznik zajętej pamięci utworu = 0, a sterta newlib i FreeRTOS wracają do wartości sprzed utworu (powtórzyć po kilkanaście razy).
- **ZROBIONE 2026-12-31 – `common/device_audioFilesPlayer_decoderMemory`:** lista bloków jednego utworu; po każdym przydziale sprawdza, czy zostaje `RAM_RESERVE_FOR_RADIO` (64 KB w jednym kawałku), a jeżeli nie, przydział się nie udaje i plik jest pomijany. Biblioteka używa jej przez `#define malloc / calloc / realloc / free` w swoim `...Library.c`; destruktor dekodera woła `decoderMemoryFreeAll()`. `audioFilesPlayer` bez zmian. Małe pliki (1–2 KB na kilka minut): `setPcmSize()` w `_decoderTimeline`.
- **Sprawdzone na radiu (MOD / IT):** 12 obiegów po 6 plików (duże, za duże, uszkodzone): wolna pamięć wraca co do bajta (813 968 B, FreeRTOS 73 928 B); po wyjściu z SD 0 KB; po wyjęciu karty w połowie otwierania (zajęte już 103 i 651 KB) po chwili 0 B. Narzędzia: `wyciek.py`, `zrodla.py`, `otwieranie.py`, `retro_radio.py`. Nie sprawdzone: power off i utrata łącza (ta sama droga co wyjście z SD: `DestroyInit`).
- **RAM (z `.map` / `.ld`, 2026-12-31):** główna 960 KB, na stałe zajęte ok. 156 KB, więc na dekoder i plik do ok. 800 KB (389 KB to część jeszcze nigdy nieużyta). Całkiem wolne: `RAM_CD` 128 KB, DTCM 2 × 64 KB, `RAM_SRD` 32 KB. Pomysł, niesprawdzony: `ucHeap` do `RAM_CD` = 128 KB więcej w głównej.
- **Plik nie mieści się w RAM → nie jest odtwarzany** (log i następny plik). Bez stałego limitu rozmiaru, bo ilość wolnego RAM będzie się zmieniać z nowymi funkcjami.
- Metoda `audioFilesPlayer::allocateWholeFile(fileSize)`: (1) próba przydziału bloku na plik (`new (std::nothrow)`), (2) próba przydziału zapasu dla radia `RAM_RESERVE_FOR_RADIO` (`hwConfigFile.h`, na start 64 KB), (3) zapas zwolnić, zwrócić blok pliku. Nieudany krok 1 albo 2 → zwolnić wszystko, `nullptr`. Samo pytanie „ile wolne” nie wystarcza: pamięć może być pocięta, a inny task może ją zabrać między sprawdzeniem a przydziałem. Pamięć dekodera przydzielić wcześniej.
- Zwolnienie: koniec utworu i `DestroyInit`. Stosy tasków są na osobnej stercie FreeRTOS (128 KB) – duży plik im nie zagraża.
- Metodę dodać dopiero z pierwszym formatem z gier (bez martwego kodu).

**Jedna wspólna obsługa „nie da się zagrać”** (za duży, uszkodzony, nieznany format): log i następny plik. Po jednym pełnym przejściu bez żadnego pliku do zagrania – stop i log, bez przeskakiwania w kółko. Licznik ze skanu nadal obejmuje pominięte pliki (skan patrzy na rozszerzenia).

### 9.6 Pamięć dekoderów
- Dekoder i bufor PCM są przydzielane na każdy plik (`new (std::nothrow)`, sterta newlib) i zwalniane po nim; naraz istnieje jeden dekoder. Brak pamięci → log i następny plik.
- Gdyby sterta się dzieliła: jeden wspólny obszar (arena) na całe wejście do menu.

### 9.7 Sprzęt SD / USB – do sprawdzenia i poprawki (analiza schematu 08 All_togother, 2026-12-21)
- **Gdy firmware nie startuje** (albo startuje dopiero po NRST): najpierw kwarc HSE 8 MHz (X1, SYSCLK z PLL ← HSE) – kondensatory X1 (20 pF), połączenie z PH0/PH1 (zworka J3?), czy `HAL_RCC_OscConfig` nie kończy się `Error_Handler` (debugger). Na płytce testowej startuje (2026-12-22).
- **Kolejność diagnozy, gdy USB nie wykrywa pendrive'a** (USB wcześniej nigdy nie było uruchamiane): (1) zegar USB – w CubeMX teraz HSI48; w trybie HOST CRS nie dostraja HSI48 (synchronizacja do SOF działa tylko w trybie device) → przestawić zegar USB na PLL (np. PLL3Q = 48 MHz) z HSE; (2) kwarc X1 – jak wyżej; (3) `USB_OTG_HS.dma_enable` → DISABLE; (4) R12/R13 22 Ω szeregowo na D+/D− – wbudowany PHY FS ich nie wymaga (ew. 0 Ω).
- **Kolejność diagnozy, gdy SDIO nie działa:** (1) **wylutować obecne diody TVS D6–D11 (ESD5Z5.0T1G)** z linii SD – 80 pF na linię łamie specyfikację SD (~40 pF łącznie na linię); test bez ochrony, potem wlutować zamiennik (niżej); (2) wylutować rezystor podciągający na SDIO_CLK; (3) na koniec sprawdzić, czy rezystory podciągające z PCB (R25–R29, R31, 10–47k) są potrzebne, czy wystarczą wewnętrzne STM32 (~40 kΩ – mieszczą się w 10–90 kΩ wymaganych przez SD, ale działają dopiero po konfiguracji pinów; rekomendacja: zewnętrzne na CMD/D0–D3 zostawić, CLK bez rezystora, w CubeMX bez wewnętrznych).
- **Diody TVS – obecnie ESD5Z5.0T1G (onsemi):** 80 pF, ograniczanie 18,6 V @ 9,4 A – za duża pojemność na linie danych, słaba ochrona pinów 3,3 V. Na VBUS może zostać.
  - Niezgodność w schemacie: symbol `Diode:ESD9B3.3ST5G` (dwukierunkowa 3,3 V, SOD-923) vs wartość / footprint ESD5Z5.0T1G (jednokierunkowa 5 V, SOD-523) → sprawdzić na PCB orientację (katoda na linii, anoda na GND).
  - **Zamiennik – jeden typ wszędzie: USBLC6-4SC6** (ST, SOT-23-6, 4 linie, ~3–4 pF, 5 V):
    - USB: 1 szt. – D+, D− (2 linie wolne), pin 5 (VBUS) → +5V gniazda, pin 2 → GND.
    - SD: 2 szt. – (CLK, CMD, D0, D1) + (D2, D3), pin 5 → **+3V3** (zasilanie karty, NIE +5V), pin 2 → GND.
    - Numery pinów podane z pamięci – sprawdzić w karcie katalogowej ST przed zmianą PCB.
  - Alternatywa SD: EMIF06-MSD02N16 (ST, 6 linii, filtr EMI + ESD, dedykowany microSD, QFN 3,5 × 1,2 mm – trudny do lutowania ręcznie, dostępność do sprawdzenia). Alternatywa USB: USBLC6-2SC6 (2 linie + VBUS).
- Zmiany w plikach KiCad – tylko przez użytkownika.

### 9.8 Cache + MPU dla wszystkich DMA (życzenie użytkownika 2026-12-25)
**Cel:** cały tor danych ma korzystać z cache: I2C (ESP32), odczyt plików z SD (SDIO) i USB, kopiowanie zdekodowanego audio do bufora I2S, wysyłanie I2S na szynę. Wymaga konfiguracji MPU.

**Zasada:** DMA omija cache procesora, więc sam transfer nie przyspieszy. Zyskuje CPU: dekodowanie, kopiowanie, FatFs. Bez MPU (albo clean / invalidate) po włączeniu D-Cache CPU i DMA widzą różne dane. Dlatego: **bufory DMA w regionie MPU bez cache, cała reszta RAM z cache.**

**Stan w kodzie (2026-12-29):** wszystkie bufory DMA są w `RAM_DMA`. I-Cache i D-Cache wyłączone, MPU włączone (jeden region, `RAM_DMA`); DMA mają I2C1 (DMA1 Stream0 / 1), I2S1 TX (DMA1 Stream2, kołowe), SDMMC1 (własne IDMA) i USB HS (własne DMA). RAM AXI `0x24000000`, 1024 KB.

| Tor | Bufor w `RAM_DMA` |
|---|---|
| I2C1 RX / TX | `i2cDmaBuffer` 32 B, wspólny (mutex szyny); `pData` zostaje na stercie |
| SD / USB → bufor pliku | `fileMemory` 36 KB (`device_audioFilesPlayer.cpp`) |
| Dekoder → I2S | `i2sMemory` 16 KB; PCM dekodera w zwykłym RAM z cache, kopiuje CPU |
| FatFs | `fileSystemMemory`, `audioFileMemory` (`device_fatfs.cpp`), `scratch` USB; `SDFatFS` / `USBHFatFS` z CubeMX nieużywane |
| USB HS | `usbhMscMemory`, `hUsbHostHS`; wariant awaryjny: `dma_enable = DISABLE` (CPU czyta FIFO) |

**Region MPU `RAM_DMA`** (64 KB, `0x240F0000`) jest w kodzie: `MPU_Config()`, `STM32H7A3RITX_FLASH.ld`. Rozmiar regionu MPU = potęga 2, adres wyrównany do rozmiaru.

**Zajęte 62 176 z 65 536 B (2026-12-30).** Zasada: tylko to, czego dotyka DMA – `pData` kolejek I2C i pamięć dekodera NIE. Bufor: makro `DMA_NOCACHE` (`hwConfigFile.h`). Brak miejsca = błąd linkera → region 128 KB od `0x240E0000` (`.ld` i CubeMX).

**Pułapki:**
- Sekcja NOLOAD nie jest zerowana przy starcie → zerować jawnie przed użyciem.
- DTCM się nie nadaje: DMA1 / 2 i IDMA SDMMC nie mają do niego dostępu.
- Clean / invalidate działa na liniach 32 B: bufor z cache musi mieć adres i rozmiar wyrównane do 32 B, inaczej invalidate niszczy sąsiednie zmienne. Dlatego nie robić tego na ramkach `pData` ze sterty.
- `sd_diskio.c` przy `ENABLE_SD_DMA_CACHE_MAINTENANCE` wyrównuje tylko adres początku w dół – ten sam problem przy niewyrównanym buforze.

**Po co, skoro nie ma QSPI:** kod idzie z wewnętrznego flasha z `FLASH_LATENCY_6` (6 dodatkowych taktów na odczyt przy 280 MHz), a pętle dekodera powtarzają się, więc w dużej części pójdą z cache. MP3 tego nie potrzebuje (najwyżej 27 %), zapas jest dla cięższych kodeków (APE, TTA, Opus, ALAC) i dla QSPI.

**PLAN WŁĄCZENIA (użytkownik 2026-12-29: oba przed kodekami, najpierw I, potem D; nigdy oba naraz, bo nie byłoby wiadomo, który psuje):**
1. Skończone testy ręczne (lista na początku 9.0). Punkt odniesienia bez cache: dekodowanie najwyżej 27 % (48 kHz stereo), najdłuższa ramka 8,5 ms.
2. **I-Cache:** użytkownik w CubeMX (Cortex_M7 → CPU ICache) włącza i generuje kod. Claude: przejrzeć `git diff` po generowaniu (9.0 „Po każdym generowaniu z CubeMX”, `FLASH.ld`, `MPU_Config()`, sekcje USER CODE), kompilacja, wgranie.
   - Test: start, klawisze, przejście przez wszystkie źródła, SD ↔ BT, wyjęcie karty, 15 min grania; D16. Commit i push.
3. **Przed D-Cache, na kodzie po I-Cache:** jeszcze raz sprawdzić każdy bufor przekazywany do DMA (tabela wyżej, `grep DMA_NOCACHE`) i plik `.map`: wszystkie w `0x240F0000–0x240FFFFF`. Szczególnie `f_read()` do bufora podanego przez wywołującego: przy pełnych sektorach IDMA pisze wprost do niego. `MPU_Config()` ma się wykonać przed włączeniem D-Cache.
4. **D-Cache:** użytkownik w CubeMX (CPU DCache). Claude: `git diff`, kompilacja, wgranie. `ENABLE_SD_DMA_CACHE_MAINTENANCE` zostaje wyłączone (bufory są poza cache).
   - Test: I2C z ESP32 (BT, diody, silnik, power off), skan karty (15 katalogów, 35 plików), D2 (dane pliku = CRC z PC), D3, przewijanie, wyjęcie karty w graniu, pauzie i przewijaniu, wznowienie przez wszystkie źródła, D14, D16, na koniec D13 (1 h). Commit i push.
   - Objawy błędu z cache: stare albo poszatkowane dane, szum, zła lista plików, błędne ramki I2C, często losowo. Wtedy wyłączyć tylko D-Cache i sprawdzić, czy objaw znika.
   - Wstrzykiwanie przez debugger: najpierw sprawdzić na jednej zmiennej, że zapis z debuggera widzi program (przy D-Cache może trafić tylko do RAM), inaczej wyniki testów będą fałszywe.
5. USB z D-Cache: dopiero, gdy będzie przewód (bufory USB już są w `RAM_DMA`, nietestowane).
6. Wyniki wpisać tutaj i do 9.10 D16:

| | bez cache | I-Cache | I + D-Cache |
|---|---|---|---|
| Dekodowanie MP3 44,1 kHz (próba przez debugger 2026-12-31) | 19–20 % | 15 % | 6 % |
| Dekodowanie MP3 48 kHz stereo, najwyżej | 27 % | – | – |
| Najdłuższa ramka | 8,5 ms | – | – |

### 9.9 Testy obsługi nośnika dla KAŻDEGO formatu – po napisaniu dekoderów (użytkownik 2026-12-27)
**Przebieg przy błędzie odczytu (także wyjęcie nośnika w czasie grania) – tak ma działać kod:**
1. Funkcja czytająca sprawdza wynik `lockIo()` i `f_read()`. Przy błędzie **NIE przekazuje danych do dekodowania – nie ustawia flagi / semafora „połowa pełna”**; także wtedy, gdy część bajtów została odczytana.
2. Bufor dekodowania (PCM) jest zerowany.
3. Na I2S idą zera: zerowany jest też cały bufor I2S, żeby kołowe DMA nie powtarzało ostatniego fragmentu dźwięku.
4. Odtwarzanie tego pliku jest zatrzymywane: dekoder zakończony, plik zamknięty, potem stop DMA i piny I2S w high-Z (`i2sOff()`).
5. **Dane do wznowienia pliku od danego miejsca (`resume`: ścieżka, `fileOffset`, `fileSize`) są zerowane** – po ponownym włożeniu granie od początku, nie od starego miejsca.
   - Dotyczy każdego wyjęcia, także gdy gra inne źródło; w NVS punkt też nie może zostać (decyzja użytkownika 2026-12-29, 9.2 A).
- Koniec pliku to nie błąd: `f_read` = `FR_OK` i mniej bajtów niż zamówiono → dane do końca zdekodować, potem następny plik.

**Testy – osobno dla każdego formatu** (pliki na karcie testowej: 9.0; najpierw SD, potem USB):

| Test | Oczekiwany wynik |
|---|---|
| Wyjęcie nośnika w trakcie grania | od razu cisza, bez powtarzania fragmentu i głośnego trzasku; log błędu; `no media`; led3 „brak nośnika”; piny I2S w high-Z |
| Ponowne włożenie | montowanie i skan od nowa, plik gra od początku |
| Wyjęcie na początku pliku (nagłówek, tag ID3, tabele MP4), w środku i tuż przed końcem | jak wyżej, bez zawieszenia |
| Wyjęcie podczas przewijania i podczas pauzy | jak wyżej |
| Szybkie wyjęcie i włożenie, kilkanaście razy | radio działa, pamięć nie ubywa (wolna sterta przed i po) |
| Wyjęcie, potem przejście na BT i z powrotem | BT gra, SD wraca po włożeniu karty |
| Plik uszkodzony lub ucięty | log i następny plik; nośnik NIE przechodzi w `ERROR` |

- Błąd `f_read` bez wyjmowania karty sprawdzić także wstrzyknięciem przez debugger (bez kodu testowego).
- Dźwięk sprawdzać mikrofonem i słuchem, high-Z w rejestrze `GPIOA MODER` (PA4 / PA5 / PA7 = `11`).

### 9.10 TESTY odtwarzacza SD: plan i wyniki (automatyczne wykonane 2026-12-29, ręczne w trakcie)
Wykonuje Claude na komputerze **w domu**: ST-LINK na STM32, port COM z logiem (USART1, 115200), głośniki podłączone, mikrofon (kamera internetowa) przy PC. Na komputerze w pracy nie ma sprzętu. Użytkownik jest potrzebny do: przekładania karty, fizycznych klawiszy (E) i oceny słuchem (F, na końcu). Plan zostaje, bo te same testy powtarza się po włączeniu cache (9.8) i dla każdego kodeka (9.12).

**A. Przygotowanie**
1. Sprawdzić: COM (log STM32, osobno ESP32), ST-LINK, mikrofon (`ffmpeg -list_devices true -f dshow -i dummy`), kompilacja Debug bez błędów. Wgranie programu do STM32 – zapytać przed pierwszym razem.
2. Tor dźwięku bez odtwarzacza plików: głośność na stałym poziomie, nagrać 5 s ciszy = poziom tła. Dźwięk „jest” = co najmniej 10 dB ponad tło.
3. Karta w czytniku PC: sprawdzić literę dysku i etykietę „MUSTANG”, skopiować zawartość na dysk. Plików użytkownika nie kasować i nie zmieniać. Potrzebne pliki dograć do katalogu `Testy/`.
4. Dla wszystkich `.mp3` zapisać listę: ścieżka, rozmiar, CRC32 (`zlib.crc32`, `%08X`), czas trwania, częstotliwość (`ffprobe`). Porównanie z logiem robi skrypt.

**B. Pliki testowe (`ffmpeg`, każdy 20 s, gdy nie podano inaczej)**

| Plik | Po co |
|---|---|
| `Testy/01/t44.mp3`, `t48.mp3` – ton 1000 Hz, 44,1 i 48 kHz, stereo 192 kbit/s | ta sama wysokość i czas trwania |
| `Testy/01/t32.mp3`, `t22_mono.mp3`, `t16.mp3` – ton 1000 Hz | pozostałe częstotliwości, mono |
| `Testy/01/mono44.mp3` – ton 1000 Hz | mono → stereo: tempo i czas |
| `Testy/01/lr.mp3` – lewy 500 Hz, prawy 1500 Hz | oba kanały grają |
| `Testy/02/skala.mp3` – 60 s, co 1 s inny ton (300 Hz + 40 Hz × sekunda) | mikrofon pokazuje, która sekunda gra: początek utworu, przewijanie, BUT2 |
| `Testy/02/skala_vbr.mp3`, `skala_okladka.mp3` (ID3 z okładką ok. 500 KB), `skala_320.mp3` | przewijanie VBR, pomijanie ID3, największy strumień i stos |
| `Testy/03/` – `a_dobry.mp3`, `b_smieci.mp3` (losowe bajty), `c_tekst.mp3`, `d_pusty.mp3` (0 B), `e_uciety.mp3`, `f_dobry.mp3` | uszkodzone pliki w obu kierunkach |
| `Testy/04_jeden/` (1 plik), `Testy/05_pusty/` (bez plików), katalogi zagnieżdżone na 9 poziomów, nazwa z polskimi znakami, `.MP3` wielkimi literami | reguły skanu |

Osobne zestawy karty (karta wraca do PC): bez plików audio; same uszkodzone pliki; jeden dobry plik; kilka tysięcy plików (skan, wyjęcie w trakcie skanu).

**C. Jak sterować i co odczytywać**
- Klawisze udaje debugger, tylko zapisem do pamięci: `pAudioFilesPlayer->workingVariables.command` (`COMMAND_…`), `isPaused`, `radioStruct.audioDevices.mp3Player.audioPlayRandom`. Funkcji z debuggera nie wołać (blokady FreeRTOS). Zapis `command` pomija `isPaused = false` z `sendCommand()` – w pauzie wpisać oba pola.
- Stan: `radioStruct.audioDevices.mp3Player.nowPlaying` (plik, `playedSamples`, `sampleRate`, `underrunCount`, `decodeLoad`), `pStorage[1]`, `isPlayError`, `stm32I2sPinsState`, `GPIOA->MODER`.
- Zatrzymanie procesora: kołowe DMA powtarza wtedy stary bufor, a po 5 s ESP32 uzna łącze za zerwane. Zatrzymywać na ułamek sekundy; `underrunCount` i dźwięk oceniać tylko w odcinkach bez zatrzymań.
- Mikrofon: nagranie WAV, częstotliwość z FFT, cisza z poziomu RMS. Pstryknięcia mikrofon wykryje tylko głośne; ciche ocenia użytkownik.

**D. Testy automatyczne**

| Nr | Test | Wynik prawidłowy |
|---|---|---|
| D1 | Start radia na SD | log skanu: liczba katalogów i plików jak na liście z PC, gra pierwszy plik |
| D2 | CRC32 każdego pliku | log `TEST CRC32` = lista z PC (suma i rozmiar) dla WSZYSTKICH plików |
| D3 | `t44` i `t48` na przemian, kilka razy | w obu 1000 Hz ± 0,5 %, ten sam czas trwania; w logu `I2S sample rate` 44100 / 48000 |
| D4 | `t32`, `t22_mono`, `t16`, `mono44` | 1000 Hz, czas 20 s; niedziałającą częstotliwość zapisać (PCM5102 bez MCLK) |
| D5 | `lr` | słychać 500 i 1500 Hz |
| D6 | Koniec pliku → następny, koniec katalogu, koniec karty → pierwszy plik | kolejność jak w skanie, początek utworu nieucięty (ton pierwszej sekundy) |
| D7 | Pauza 5 s i 5 min | cisza, `playedSamples` stoi, potem gra od tego samego miejsca |
| D8 | Następny; poprzedni przed 3 s i po 3 s; oba w pauzie; z pierwszego i ostatniego pliku karty | plik wg tabeli klawiszy, w pauzie od razu gra |
| D9 | Przewijanie w przód i w tył na `skala*` | skok ok. 3 s (ton i `playedSamples`; VBR ± 1 s); w tył zostaje na początku; w przód za końcem gra następny |
| D10 | Losowo: co najmniej 100 zmian pliku | nigdy ten sam dwa razy z rzędu, każdy katalog wylosowany; po wyłączeniu po kolei od bieżącego |
| D11 | Uszkodzone pliki w przód i w tył | pominięte z logiem, nośnik nie w `ERROR`, bez zawieszenia |
| D12 | Szybkie polecenia: 200 losowych co 50–800 ms | radio działa, `isPlayError` = 0, gra dalej |
| D13 | Granie 1 h | `underruns 0` w każdym pliku, bez błędów DMA |
| D14 | Pamięć: wolna sterta FreeRTOS i newlib po 20 plikach i po 20 przejściach SD ↔ BT | po pierwszym przejściu wartość się nie zmniejsza |
| D15 | Stos: `free stack` w logu po `skala_320`, VBR i mono; stosy `sdScan`, `mediaDetect` | dekoder co najmniej 2 KB (przydzielone 24 KB) |
| D16 | Obciążenie dekodera z logu, bez cache, potem z cache | zapisać [%] i najdłuższą ramkę; poniżej 100 % |
| D17 | Wstrzyknięty błąd `f_read` i błąd DMA | cisza, log, led3 błędu, piny I2S w high-Z |

**E. Z użytkownikiem (ręce)**
- Fizyczne klawisze BUT2 / BUT3 / BUT4 krótko i długo (droga ESP32 → I2C → menu, powtarzanie co 750 ms), BUT1 i BUT5 nic nie robią.
- Wyjmowanie karty wg tabeli 9.9, w tym w trakcie skanu, pauzy, przewijania i testu CRC32 (`TEST CRC32: ERROR`). Klawisz w trakcie CRC32 też daje `ERROR 0` – to nie błąd karty.
- **Wyjęcie karty w trakcie skanu i ponowne włożenie, kilka razy** (błąd poprawiony, wymuszany dotąd debuggerem). Gdy radio stanie: sprawdzić debuggerem, czy task `mediaDetect` stoi w `SD_SendSDStatus()` / `SD_FindSCR()`.
- SD → BT → wymiana karty → SD: ma zagrać pierwszy plik nowej karty.
- SD → BT → SD oraz power off w środku utworu: piny I2S w high-Z, bez śmieci na szynie.
- Led3: brak karty, skan, bez plików audio, same uszkodzone, gotowa po kolei / losowo; dobrać odcień `COLOR_GREEN_DARK`.

**F. Na samym końcu – tylko słuch użytkownika**
- Jakość: stereo, mono (oba głośniki jednakowo), 44,1 i 48 kHz na przemian na prawdziwej muzyce.
- Pstryknięcia: pauza, zmiana pliku, przewijanie, zmiana częstotliwości, wyjście z SD. Czy skok 3 s jest wygodny.

**Po testach:** wyniki D1–D17 dopisać tutaj (data, wynik, liczby). Kod testu CRC32 usunięty 2026-12-29 (użytkownik): na SD sumy się zgadzały; do USB w razie potrzeby odtworzyć z historii git. Pomiar dekodowania zostaje tylko w Debug, do sprawdzenia wszystkich kodeków.

**WYNIKI 2026-12-29** (klawisze udawane debuggerem, karta: 15 katalogów, 35 plików `.mp3`; lista plików z sumami i kopia karty: `D:\MustangRadio_SD_kopia_2026-12-29`):

| Nr | Wynik |
|---|---|
| D1 | OK: 15 katalogów, 35 plików |
| D2 | OK 34 z 35; `Zażółć gęślą jaźń.mp3` się nie otwierał (strona kodowa 850, poprawione). CRC nie wykrywa błędów po skoku (czyta od początku pliku) |
| D3, D4 | OK: 16 / 22,05 / 32 / 44,1 / 48 kHz i mono: 1000 Hz, ok. 20 s, także bez MCLK |
| D5, D6 | OK: 500 i 1500 Hz; kolejność jak w skanie, naturalny koniec → następny, po ostatnim pierwszy |
| D7 | OK: pauza 5 s i 5 min, pozycja stoi, gra dalej |
| D8, D9 | OK pozycja (także w pauzie, VBR, losowo); dźwięk po skoku był uszkodzony, poprawione (9.11, odczyt od początku sektora) |
| D10 | OK: 98 zmian, bez powtórki pod rząd, wszystkie 15 katalogów |
| D11 | OK w obie strony, nośnik nie w `ERROR`; część plików była pomijana bez logu, poprawione |
| D12 | OK: 204 szybkie polecenia |
| D13 | **OK 2026-12-29**, wersja `dbcef726`: 60 min, 43 utwory do końca, 0 `underruns`, 0 błędów DMA i łącza, sterta bez zmian (73928 B) |
| D14 | sterta FreeRTOS 73928 / minimum 72408 B, stała; newlib nie rośnie po pierwszych przejściach; 8 pełnych obiegów SD → … → BT → SD bez resetu: sterta wraca do 73928 B (zaplanowanych 20 nie było) |
| D15 | wolny stos dekodera 6412 B |
| D16 | bez cache najwyżej 27 % (48 kHz stereo), najdłuższa ramka 8,5 ms |
| D17 | OK: błąd `f_read` (`FIL.err`) i DMA (`i2sBuffer.aborted`) → log, I2S w high-Z; led3 nieoglądana |

**Testy ręczne z użytkownikiem 2026-12-29 i 30 – OK:** klawisze SD krótko i długo, led3 w trybie losowym, wznowienie po przejściu przez wszystkie źródła, wyjęcie karty (w graniu, pauzie, przewijaniu, gdy gra inne źródło), korektor na fizycznych klawiszach, telefon na BT (łączy się bez parowania, BUT3).

**ZOSTAŁO:** lista „DO CZEGO POTRZEBNY JEST UŻYTKOWNIK” na początku 9.0.

Potem I-Cache i D-Cache wg 9.8. Test D2 (CRC32) wymaga odtworzenia kodu z historii git albo porównania danych debuggerem.

### 9.11 Przeglądy kodu odtwarzacza (2026-12-29) – wynik
Trzy przeglądy i testy na radiu. **Wycieków, zakleszczeń ani drogi do nadawania STM32 i ESP32 naraz nie znaleziono;** sterta stała (D14). Wszystkie znalezione błędy (pkt 1–5, N1–N9, L1–L4, SD-1, klawisze w korektorze, zmiana częstotliwości w środku pliku) są poprawione i sprawdzone na radiu. Pełne opisy: komentarze w kodzie, `git show 85025cd2:KONTEKST_MP3.md` (9.11). Niepoprawione celowo: `KONTEKST_ZNANE_BUGI.md`.

**Czego nie cofnąć przy dalszych zmianach:**
- Odczyt karty zawsze od adresu podzielnego przez 4: `startFileReading()` czyta od początku sektora (DMA karty gubi 2 bity adresu).
- `sd_diskio.c`, USER CODE: `SD_abortTransfer()`, własne `BSP_SD_Init()` (czas czekania ograniczony) i `BSP_SD_GetCardState()` (`osDelay(1)`). Bez nich karta wyjęta w złej chwili zawiesza `mediaDetect` albo menu.
- Symbol `SDMMC_DATATIMEOUT=3000000U` w kompilatorze C (`.cproject`, Debug i Release).
- `_CODE_PAGE 852` (CubeMX: FATFS → Code Page → Latin 2).
- `radioMenuAudioSd_ReturnInit()` wysyła BT OFF, a nie samo pytanie o stan: inaczej po zgubionej ramce ESP32 trzyma I2S i SD milczy.
- `audioDecode` powstaje tylko po udanym `fileRead` (inaczej `stopTasks()` może czekać bez końca).
- `menuFunction_equButShortPressed()` odpina klawisze audio, `ReturnInit` je przywraca.

**Ograniczenia, które zostają:**
- Karta odpowiada, ale nie daje danych (źle włożona): przy zegarze startowym menu może stać do ok. 7,5 s, przy odczycie ok. 130 ms. Przed dodaniem ZAPISU na kartę sprawdzić, czy 130 ms wystarcza.
- Przejście do pliku na końcu bardzo dużej karty: ok. 0,5 ms na pozycję (5000 plików ≈ 2,5 s ciszy).
- Wznowienie: przepada najwyżej ok. 0,14 s dźwięku. Po zmianie zawartości karty na PC numery `dirIdx` / `fileIdx` trzeba odszukać po ścieżce (ważne przy NVS).
- Zgubione wszystkie odpowiedzi ESP32 o pinach I2S: cisza do następnego `ReturnInit` (np. wejście i wyjście z korektora).
- Polskie litery razem ze znakiem spoza strony 852 (np. długi myślnik): plik się nie otworzy. MP3 zapakowane w WAV (RIFF) jest odrzucane.
- Katalog o nazwie spoza strony kodowej jest pomijany; z prawdziwym katalogiem niesprawdzone (pkt 2 listy na początku 9.0).

**Jak wymuszać błędy bez wyjmowania karty:** gdb zamienia CMD18 na CMD13 (karta odpowiada, danych nie ma) albo zły `hsd1.SdCard.RelCardAdd` (karta milczy = wyjęta). Nie odłączać PC12 (CLK): z tego pinu SDMMC bierze zegar odbiornika. Klawisze: do kolejki menu, z taska `i2cLink`.

**Zgubiony log COM5 i reset STM32:** `KONTEKST_ZNANE_BUGI.md`, obserwacja resetów. Pojedyncza zła ramka I2C w trakcie grania (link DOWN na 1 s) nie przerywa muzyki: `KONTEKST_I2C.md`.

**Zbędne i zdublowane:**
- Parametr `pFileSize` w `startFileReading()` i lokalne `fileSize` (`seekFile()`, `skipId3Tag()`, `playFile()`) – ta sama wartość jest w `fileData.fileSize`.
- Parametr `pPath` w `playFile()`, `skipId3Tag()` – zawsze `nowPlaying.filePath`.
- Nieużywane: `fatfsMedia::getState()`, `getLastIoError()`, `CircularBuffer::getHalfSize()`, stan `MEDIA_STATE_REMOVED` (warunki w SD i USB nigdy nie są prawdziwe; usunąć przy łączeniu menu SD / USB).
- `countFilesInDir()`: wyniku `FRESULT` nikt nie sprawdza → zwracać od razu liczbę plików.
- `stm32I2sPinsState` i `audioPlayRandom` bez `volatile`, a zapisuje i czyta je inny task (błędu dziś nie widać).
- Powtórzony kod: `COMMAND_FFORWARD` / `COMMAND_FREWIND` w `decodeFile()` (łączyć dopiero po testach na radiu), zamiana nośnika na enum urządzenia przy zgłoszeniu led3 (`refreshLed3()`, `mediaScanTask`).

Wiadomo i zostaje: klawisz naciśnięty dokładnie w chwili zmiany pliku może przepaść (`command` zerowane po wyborze pliku, żeby nie przeskoczyć o dwa).

### 9.12 Kodeki
**Zasady (użytkownik 2026-12-29 / 30):**
- Jeden kodek naraz: następny dopiero, gdy poprzedni przeszedł testy na PC i na radiu (także FF, FR, następny / poprzedni) i jest w commicie.
- `device_audioFilesPlayer.cpp` bez zmian: tylko klasa kodeka i wpis w `decoderSwitch`. Tylko biblioteki bez warunków otwarcia naszego kodu.

**Do powrotu:** KODEKI-1 w `KONTEKST_ZNANE_BUGI.md` – tabela K1–K15 z poważnością i trudnością naprawy, pliki nieobsługiwane i proponowana kolejność. Poważnych (klasa W) nie ma. Najpierw cache (K3, K4), potem powtórzyć `Testy2`.

**Gdy coś nie działa i nie da się szybko naprawić (użytkownik 2026-12-30):** opisać tutaj i w `KONTEKST_ZNANE_BUGI.md` (plik, metoda, miejsce, objaw, co sprawdzono), iść dalej i wrócić później.

**Struktura katalogów – obowiązuje każdy następny kodek (użytkownik 2026-12-30)**
```
Radio_main/
├── Core/Src/SileliS_code/                         (.cpp, .c)
│   ├── device_audioFilesPlayer.cpp                odtwarzacz – nie zna formatów, przy nowym kodeku BEZ ZMIAN
│   ├── device_audioFilesPlayer_decoderSwitch.cpp  rozpoznanie formatu i wybór dekodera
│   └── device_audioFilesPlayer_codecs/
│       ├── common/    decoderFile (czytanie pliku), decoderTimeline (klasa bazowa kodeków)
│       ├── mp3/  wav/  flac/
│       ├── ogg/       ogg, oggContainer (strony OGG – wspólne dla ogg, opus, speex), oggLibrary
│       ├── opus/  speex/
│       ├── aac/       aac, aacLibrary, aacLibraryTables
│       ├── m4a/       m4a, m4aFile (tabele MP4), alac, alacLibrary
│       ├── wma/       wma, asfFile (pakiety ASF), wmaLibrary
│       └── midi/  wavpack/  musepack/  tta/  ape/
├── Core/Inc/SileliS_code/                         (.h) – taki sam układ
│   └── enums_structs/device_audioFilesPlayer_decoderSwitch_enums_structs.h   lista formatów
└── Middlewares/Third_Party/<biblioteka>/          pliki autorów z licencją
```
**Nowy kodek krok po kroku:**
1. Biblioteka z plikiem licencji → `Middlewares/Third_Party/<biblioteka>/`; wpis w licencjach (`KONTEKST_MONETYZACJA_PODPIS_Ed25519.md` pkt 4 i 4b). Biblioteka z plikami `.c/.cpp`: dopisać katalog do `excluding` w `.cproject` (Debug i Release).
2. Nasza klasa → `device_audioFilesPlayer_codecs/<kodek>/device_audioFilesPlayer_<kodek>.cpp` (Src) i `.h` (Inc). Dziedziczy po `audioFilesPlayerDecoderTimeline` (biblioteka umie skoczyć do próbki) albo wprost po `audioFilesPlayerDecoderSwitch` (dostaje dane kawałkami, jak MP3).
3. Kompilacja biblioteki → `device_audioFilesPlayer_<kodek>Library.c` w tym samym podkatalogu Src: dołącza pliki autorów, włącza `O2`, całość w `#if __has_include(...)`. Biblioteka z jednego nagłówka (`dr_flac`, `minimp3`) tego pliku nie potrzebuje.
4. Ścieżki: nasz nagłówek `<SileliS_code/device_audioFilesPlayer_codecs/<kodek>/device_audioFilesPlayer_<kodek>.h>`; biblioteka `"../../../../../Middlewares/Third_Party/..."` (pięć poziomów w górę; w samym `decoderSwitch.h` trzy).
5. `decoderSwitch.h` (`AUDIO_CODEC_...`, `extension[]`), `enums_structs` (`audioFormat_t`), `decoderSwitch.cpp` (`#include`, `detectFormat()`, `createDecoder()`, `getFormatInfo()`).
6. Kompilacja (Clean) z biblioteką i bez niej, test na PC i na radiu, wynik do tabeli E, wiersz w `README.md`, commit i push.

**Zasady dla klas kodeków (2026-12-30):**
- Nagłówek i tabele czyta `audioFilesPlayerDecoderFile` (drugi uchwyt do tego samego pliku, `lockIo()`), bo po wznowieniu dekoder dostaje dane od środka pliku. Dane dźwięku zawsze z `decodeFrame()`.
- Miejsce w utworze: `audioFilesPlayerDecoderFile::getPlayedSamples()`, czytać dopiero w `decodeFrame()` (po `reset()` jest jeszcze stare).
- Zły nagłówek albo brak pamięci: `isReady()` = false, `createDecoder()` usuwa dekoder, plik pominięty.
- Biblioteka sama prosi o dane i umie skoczyć do próbki (FLAC, OGG, WavPack, Musepack, TTA, APE): dziedziczyć po `audioFilesPlayerDecoderTimeline`. Dane czyta z pliku sama, a skoki są dokładne.
- `audioFilesPlayerDecoderFile::read()` czyta kartę po 4 KB do własnego bufora w `RAM_DMA` (`readBuffer`; zajęte 62 176 z 65 536 B); czytanie po pół sektora zajmowało w FLAC 96 kHz 51 % czasu zamiast 29 %.
- Biblioteka z plików `.c`: własny katalog w `Middlewares/Third_Party/`, wykluczony z automatycznej kompilacji w `.cproject` (`excluding`, Debug i Release) i jeden plik `device_audioFilesPlayer_<nazwa>Library.c`, który ją dołącza z `#pragma GCC optimize ("O2")`, `"no-strict-aliasing"` i `always_inline`. Foldery nagłówków, których biblioteka szuka po samej nazwie (libogg, opus, sonivox), są w ścieżkach projektu, jak FatFs. Nowych katalogów poza `Third_Party` nie tworzyć (użytkownik 2026-12-30).
- **Bez biblioteki:** sprawdzać pełnym budowaniem (Clean) po przeniesieniu katalogu biblioteki POZA `Radio_main` – sama zmiana nazwy w `Middlewares` sprawia, że CubeIDE zaczyna go kompilować. Sprawdzone 2026-12-30 bez OGG, Opus, AAC i ALAC.
- **Uszkodzone pliki:** każdy kodek przepuścić na PC przez tysiąc losowo popsutych plików z AddressSanitizerem. Znalezione tak błędy bibliotek: ALAC (sprawdzane w `audioFilesPlayerAlacCore::decode()`), AAC (poprawione w `Middlewares/Third_Party/pvaac`: `get_tns.cpp`, `extractframeinfo.cpp`, `sbr_reset_dec.cpp`, zmiany opisane na początku plików). Zostają krótkie odczyty tuż za ramką (nieszkodliwe na STM32).
- **Zgodność na PC nie wystarcza:** OGG był na PC poprawny, a na STM32 fałszował (typ `ogg_int32_t` jako `long` przy wskaźnikach do `int`). Każdy kodek sprawdzić mikrofonem na tonie 1000 Hz.
- `bytesUsed` = 0 tylko na samym końcu pliku; `getMinInputSize()` najwyżej 4096.

**Testy nowego kodeka**
1. Bibliotekę pobrać z oficjalnego źródła POZA repo, zapisać wersję, przeczytać licencję w źródle.
2. PC (narzędzia `pc\` w 9.0): zgodność z `ffmpeg`, skoki, pliki uszkodzone i ucięte, plik o złym rozszerzeniu. Sprawdzić też rozmiar we flash, RAM i stos.
3. Radio: D1–D6, D8, D9, D11, D13 (15 min), D14–D16 z 9.10; przełączanie między formatami i częstotliwościami, MP3 nadal gra (jeden plik). Pozostałych działających formatów nie sprawdzać ponownie (wyjątki: zasady na początku 9.0).
4. Pliki testowe w `Testy/<format>/`: ton 1000 Hz w 44,1 i 48 kHz, `lr`, mono, `skala`, plik o największym strumieniu, ucięty, ze śmieciami. Plików muzycznych nie commitować.
5. Użytkownik na końcu: słuch (prawdziwy utwór, mono, pstryknięcia) i wyjęcie karty w graniu, pauzie i przewijaniu (9.9).

**E. Wyniki kodeków**

| Kodek | Biblioteka, wersja | Próba na PC | Flash / RAM / stos | Obciążenie na STM32 | Przewijanie | Słuch |
|---|---|---|---|---|---|---|
| MP3, MP2, MP1 | minimp3 | tak | stos ok. 17,5 KB | najwyżej 27 % bez cache | działa | do oceny (9.10) |
| WAV, AIFF, W64 (PCM 8–32 bit, float, A-law, µ-law, MS / IMA ADPCM) | dr_wav 0.14.7 | zgodne z `ffmpeg` co do bitu (float: ±1) | bez dużych buforów | PCM do 4 %, ADPCM do 12 % | działa, dokładne | do oceny |
| FLAC (16 / 24 bit, do 96 kHz; więcej niż 2 kanały: gra dwa pierwsze) | dr_flac 0.13.5 | zgodne z `ffmpeg` co do bitu | w bibliotece blok x kanały x 4 B | 7–11 %, 96 kHz / 24 bit 29 % (z czekaniem na kartę) | FF, FR, pauza, następny / poprzedni sprawdzone na radiu; skoki dokładne co do próbki | do oceny |
| OGG Vorbis (także sklejony z części o różnej częstotliwości; więcej niż 2 kanały: lewy i prawy przód) | Tremor + libogg, `Middlewares/Third_Party/` | zgodne z `ffmpeg` do ±2 | tabele i strona OGG; po próbach na radiu zostaje co najmniej 374 KB sterty | do 20 % | FF, FR, pauza, następny / poprzedni sprawdzone na radiu; skoki dokładne co do próbki, przy skoku ok. 0,2 s ciszy | do oceny |
| AAC w plikach .aac (ADTS): LC, HE-AAC, HE-AAC v2; mono i stereo, 8–96 kHz, także zmiana częstotliwości w pliku | PacketVideo aacdec z Androida 4.0, `Middlewares/Third_Party/pvaac` | LC zgodne z `ffmpeg` do ±5; PNS i górne pasma HE-AAC różnią się losowym szumem (HE-AAC v1: górne pasma zwykle ok. 1–2,5 dB głośniej); HE-AAC v2 (PS) zgodny na PC oprócz fazy prawego kanału (K15), na radiu niesprawdzony (K6) | 108 KB sterty, 111 KB flasha | LC do 17 %, HE-AAC do 34 % (w M4A) | FF, FR, pauza, następny / poprzedni sprawdzone na radiu; skoki dokładne | do oceny |
| M4A, M4B, MP4 (z filmu sam dźwięk): AAC i ALAC (16 / 24 bit, do 96 kHz) | własny parser MP4 + PacketVideo + Apple ALAC, `Middlewares/Third_Party/alac` | ALAC zgodne z `ffmpeg` co do bitu, AAC jak wyżej | tabele MP4 czytane z nośnika po 256 B | AAC do 26 %, ALAC do 45 % | FF, FR, pauza, następny / poprzedni sprawdzone na radiu; skoki dokładne do 0,08 s | do oceny |
| OPUS (mowa i muzyka, 6–510 kbit/s, ramki 2,5–120 ms; więcej niż 2 kanały: lewy i prawy przód; sklejone) | libopus (sam dekoder), `Middlewares/Third_Party/opus`; pojemnik OGG wspólny z Vorbis: `audioFilesPlayerDecoderOggContainer` | mowa zgodna z libopus co do bitu, muzyka z `ffmpeg` do ±5 | pamięć robocza biblioteki 120 KB ze sterty, nie ze stosu | do 54 % (I-Cache wyłączony) | FF, FR, pauza, następny / poprzedni sprawdzone na radiu; skoki dokładne co do próbki, przy skoku 0,2–0,5 s ciszy | do oceny |
| MIDI (.mid, .midi, .rmi), 64 głosy, wbudowane brzmienia | Sonivox EAS, `Middlewares/Third_Party/sonivox` | nie ma z czym porównać; wysokość nut o 0,4 % za wysoko (niesłyszalne), czas zgodny | 463 KB flasha (głównie brzmienia); stos bez zmian | do 35 % | FF, FR, pauza, następny / poprzedni sprawdzone na radiu; skoki dokładne do 2 ms, ale nuta trwająca w miejscu skoku milczy do następnej | do oceny |
| WavPack (.wv): 8–32 bity i float, mono i stereo, 8–96 kHz; więcej niż 2 kanały: gra lewy i prawy przód | libwavpack (sam dekoder), `Middlewares/Third_Party/wavpack` | zgodne z `ffmpeg` co do bitu (float: ±1); 1400 uszkodzonych plików bez błędu | 29 KB flasha; na stercie cały blok pliku (zwykle ok. 60 KB, przy 96 kHz / 32 bit ok. 290 KB) | do 36 % | FF, FR, pauza, następny / poprzedni sprawdzone na radiu; skoki dokładne co do próbki, ale przy skoku krótka cisza (ok. 0,1–0,3 s) | do oceny |
| Musepack (.mpc): SV7 i SV8, mono i stereo, 32–48 kHz | libmpcdec r495, `Middlewares/Third_Party/musepack` | zgodne z `ffmpeg` do ±1 (biblioteka poprawnie obcina 481 próbek opóźnienia filtru, `ffmpeg` nie); 1600 uszkodzonych plików bez błędu | 31 KB flasha, 6 KB RAM, ok. 65 KB sterty | do 19 % | FF, FR, pauza, następny / poprzedni sprawdzone na radiu; skoki dokładne, przy skoku krótka cisza (ok. 0,05 s) | do oceny |
| TTA (.tta), TTA1: 8 / 16 / 24 bity, mono i stereo, 8–96 kHz | libtta 1.2, `Middlewares/Third_Party/libtta` | zgodne z `ffmpeg` co do bitu; 700 uszkodzonych plików bez błędu | 5 KB flasha, 5 KB RAM | 43 % przy 44,1 kHz (I-Cache wyłączony) | FF, FR, pauza, następny / poprzedni sprawdzone na radiu; skoki dokładne co do próbki, przy skoku krótka cisza (ok. 0,1–0,3 s) | do oceny |
| SPEEX (.spx), mono i stereo, 8 / 16 / 32 kHz i nietypowe (48 kHz), także VBR i kilka ramek w pakiecie | libspeex (sam dekoder, liczby zmiennoprzecinkowe), `Middlewares/Third_Party/speex`; pojemnik OGG wspólny z Vorbis i Opus | zgodne z libspeex w `ffmpeg` do ±2; 1300 uszkodzonych plików bez błędu | 28 KB flasha | 17–26 % (I-Cache wyłączony) | FF, FR, pauza, następny / poprzedni sprawdzone na radiu; skoki dokładne do ok. 11 ms, przy skoku ok. 0,2 s ciszy | do oceny |
| MOD, XM, S3M, IT (moduły muzyczne; także M!K! i FLT4) | libxmp-lite 4.6.2 (MIT), `Middlewares/Third_Party/libxmp-lite`; dźwięk 44,1 kHz stereo | 40 modułów: czas zgodny z libopenmpt (`ffmpeg`) do 0,2 s, przebieg głośności zgodny; skoki zgodne z graniem od początku co do próbki, IT do ok. 70 ms; 786 uszkodzonych plików bez błędu i bez wycieku | 90 KB flasha; RAM utworu 105–665 KB, za duże pomijane; wolny stos 6324 B | 4–12 % bez cache | 2026-12-31 na radiu: klawisze, koniec, wznowienie, wyjęcie karty (granie, pauza, FF, FR, w połowie otwierania), zmiana źródeł, uszkodzone pliki, polskie nazwy, ton 1000 Hz mikrofonem, 15 min grania bez braków | do oceny |
| SID (Commodore 64: PSID, RSID; do 3 układów) | cRSID 1.0 (licencja WTF), `Middlewares/Third_Party/crsid`; dźwięk 44,1 kHz mono; domyślny utwór przez 3 minuty | dźwięk po naszym przyspieszeniu identyczny co do próbki z oryginałem (15 plików); skoki co do próbki; ponad 3000 uszkodzonych plików bez błędu; bez wycieku | 42 KB flasha; RAM utworu 332–590 KB (rośnie z czasem: zapis stanu C64 co 5 s do przewijania) | bez cache: 1 układ 32–45 %, 2 układy 67–68 %, RSID 47–88 %, `Arkanoid` 123 % (K18); z I + D-Cache przed ostatnim przyspieszeniem 13–41 % | 2026-12-31 na radiu: klawisze, pauza, koniec po 180 s, wznowienie, wyjęcie karty (granie, pauza, FF, FR, w trakcie otwierania), zmiana źródeł, uszkodzone i za duże pliki, 3 min grania, ton 999 Hz mikrofonem. Nie sprawdzone: 3 układy SID (brak pliku) | do oceny |
| Gry: NSF, SPC, GBS, VGM, VGZ | Game Music Emu 0.6.4 (LGPL 2.1), emu2413 (MIT), puff (zlib) – `Middlewares/Third_Party/game-music-emu` i `puff`; stereo, SPC 32 kHz, reszta 44,1 kHz; domyślny utwór | skoki co do próbki we wszystkich formatach; zgodność obwiedni z ffmpeg 0,70–1,00; 1548 uszkodzonych plików bez błędu; bez wycieków | 107 KB flasha; RAM utworu 80–550 KB | bez cache: NSF 3–10 %, GBS 3–11 %, SPC 52–63 %, VGM z PSG 1–2 %, z YM2612 48–59 %, z YM2413 63 % (przed poprawką kawałka FM 71 % i 33 braki w 5 s, po niej 0) | 2026-12-31 na radiu: klawisze, pauza, koniec, wznowienie, zmiana źródeł (poza SD 0 KB), wyjęcie karty w graniu, pauzie, FF, FR, uszkodzone i za duże pliki, koniec po ciszy (Antipop SID 48,7 s, jak na PC), 3 min ciągłego grania SPC bez braków. Nie sprawdzone: wyjęcie karty w trakcie otwierania (SD-2), NSF z układami innymi niż FDS (brak plików) | do oceny |
| APE (.ape), Monkey's Audio 3.95 i nowsze: 8 / 16 / 24 bity, mono i stereo, 8–96 kHz | nasz dekoder w C na podstawie SDK 13.74, `Middlewares/Third_Party/monkeysaudio` | zgodne z `ffmpeg` co do bitu na PC (poziomy 1000–5000); na radiu bufor I2S zgodny ze wzorcem; 1000 uszkodzonych plików bez błędu | 7 KB flasha | Normal 54–60 % (I-Cache wyłączony), na próbę z I-Cache 49 % | FF, FR, pauza, następny / poprzedni sprawdzone na radiu; skoki dokładne, ale z ciszą: zwykle do ok. 1 s, w plikach 3.95–3.97 do kilku sekund (KODEKI-1) | do oceny |
| WMA (.wma): Standard v1 i v2, mono i stereo, 8–48 kHz, także z rezerwuarem bitów | FFmpeg n7.1 (LGPL 2.1), `Middlewares/Third_Party/ffmpeg_wma`; parser ASF własny | 39 plików zgodnych z `ffmpeg` do ±1 (24 zakodowane w `ffmpeg`, 2 z karty, 13 z archiwum próbek FFmpeg); 1298 uszkodzonych plików bez błędu | 51 KB flasha, ok. 311 KB sterty zajęte w czasie grania (wolne 497 KB), wolny stos 6324 B | 20 % (bufor I2S zgodny z `ffmpeg` do ±1) | FF, FR, pauza, następny / poprzedni, początek, koniec pliku, losowo i powrót z innych źródeł sprawdzone na radiu; skoki dokładne do 1 ms, z rezerwuarem bitów do ok. 25 ms, przy skoku krótka cisza (ok. 0,1 s) | do oceny |

**AAC nie gra:** więcej niż 2 kanały, AAC Main / SSR, kilka bloków w ramce ADTS (plik jest pomijany). **M4A nie gra:** plików uciętych bez `moov`, dźwięku innego niż AAC / ALAC. **FDK-AAC niepotrzebny** – odpada obowiązek udostępniania źródeł.

**Licencje i usuwanie bibliotek (2026-12-30)**
- **Zgodność z licencjami:** zostawić pliki licencji i nagłówki, oznaczać zmienione pliki, a do firmware dołączyć `THIRD_PARTY_LICENSES` (**jeszcze niezrobione**). Dokładna lista dla każdej biblioteki: `KONTEKST_MONETYZACJA_PODPIS_Ed25519.md` pkt 4b, WMA: pkt 5.
- **Żeby wyłączyć kodek** (tylko z powodu licencji, patentów albo braku miejsca – jego pliki przestaną grać, inny kodek ich nie przejmie): usunąć CAŁY katalog biblioteki z `Middlewares/Third_Party/` i zrobić Clean. Nic więcej nie zmieniać: rozszerzenie znika z listy skanu, a nasza klasa kompiluje się jako pusta.
- **Sprawdzone pełną kompilacją (Clean):** bez każdej biblioteki osobno i bez wszystkich 13 naraz, 0 błędów. Na radiu tych wersji nie uruchamiano. Skrypt: `D:\MustangRadio_narzedzia_testowe_2026-12-30\bezbibliotek.sh`.

| Usunięty katalog | Znikają formaty | Program mniejszy o |
|---|---|---|
| `minimp3` | MP3, MP2, MP1 | 19 KB |
| `dr_libs` | WAV / AIFF / W64 i FLAC | 70 KB |
| `tremor` | OGG Vorbis | 69 KB |
| `opus` | Opus | 98 KB |
| `speex` | Speex | 28 KB |
| `libogg` | OGG Vorbis, Opus i Speex | 209 KB |
| `pvaac` | AAC i całe M4A / MP4 (także ALAC) | 130 KB |
| `alac` | całe M4A / MP4 (także z AAC); pliki `.aac` zostają | 16 KB |
| `sonivox` | MIDI | 463 KB |
| `wavpack` | WavPack | 28 KB |
| `musepack` | Musepack | 28 KB |
| `libtta` | TTA | 5 KB |
| `libxmp-lite` | MOD, XM, S3M, IT | 90 KB |
| `crsid` | SID | 42 KB |
| `game-music-emu` | NSF, SPC, GBS, VGM, VGZ | 107 KB |
| `puff` | jak wyżej (cały kodek gier) | 107 KB razem z `game-music-emu` |
| `monkeysaudio` | APE | 7 KB |
| `ffmpeg_wma` | WMA | 51 KB |
| wszystkie (bez WMA, sprawdzone przed jego dodaniem) | odtwarzacz nie gra niczego | 965 KB |
