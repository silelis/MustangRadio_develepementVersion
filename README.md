#MustangRadio_develepementVersion

open-source software:
https://github.com/bakhshipoor/STM32H7-W25Q128-External-Loader/blob/main/LICENSE



## Odtwarzacz plików audio (STM32)

Stan na 2027-01-01, wersja rozwojowa. Źródło: karta SD. USB (pendrive) jeszcze niedostępne.

### Funkcje

| Funkcja | Klawisz |
|---|---|
| Pauza / graj dalej | BUT3 krótko |
| Następny plik | BUT4 krótko |
| Początek utworu, a w pierwszych 3 s poprzedni plik | BUT2 krótko |
| Przewijanie w przód, skoki po 3 s | BUT4 długo |
| Przewijanie w tył, skoki po 3 s | BUT2 długo |
| Granie losowe / po kolei | BUT3 długo |

- Wznowienie utworu od miejsca przerwania po powrocie z innego źródła i po ponownym włożeniu tej samej karty (nie po wyłączeniu radia).
- Granie plików ze wszystkich katalogów na karcie.
- Format rozpoznawany po zawartości pliku, nie po rozszerzeniu.
- Uszkodzone i nieobsługiwane pliki są pomijane.
- Wkładanie i wyjmowanie karty w czasie pracy; stan nośnika i odtwarzacza pokazuje dioda.
- Mono i stereo, 8–96 kHz; dźwięk na wyjściu ma 16 bitów.

### Obsługiwane pliki i użyte dekodery

**Audio**

| Rozszerzenia | Format | Dekoder | Licencja dekodera |
|---|---|---|---|
| `.aac` | AAC-LC, HE-AAC (ADTS) | PacketVideo aacdec | Apache 2.0 |
| `.ape` | Monkey's Audio 3.95 i nowsze | własny dekoder na podstawie Monkey's Audio SDK | BSD |
| `.flac` | FLAC | dr_flac | domena publiczna / MIT-0 |
| `.m4a` `.m4b` `.mp4` | AAC i ALAC w MP4 (z filmu sam dźwięk) | PacketVideo aacdec, Apple ALAC | Apache 2.0 |
| `.mid` `.midi` `.rmi` | MIDI, wbudowane brzmienia | Sonivox EAS | Apache 2.0 |
| `.mp3` `.mp2` `.mp1` | MPEG Audio Layer III / II / I | minimp3 | CC0 |
| `.mpc` | Musepack SV7 / SV8 | libmpcdec | BSD |
| `.ogg` `.oga` | OGG Vorbis | Tremor + libogg | BSD |
| `.opus` | Opus | libopus + libogg | BSD |
| `.spx` | Speex | libspeex + libogg | BSD |
| `.tta` | True Audio (TTA1) | libtta 1.2 | BSD |
| `.wav` `.aif` `.aiff` `.aifc` `.w64` | WAV, AIFF, Wave64 | dr_wav | domena publiczna / MIT-0 |
| `.wma` | WMA Standard (v1, v2) | FFmpeg | LGPL 2.1 |
| `.wv` | WavPack | libwavpack | BSD |

**Retro**

| Rozszerzenia | Format | Dekoder | Licencja dekodera |
|---|---|---|---|
| `.mod` `.xm` `.s3m` `.it` | moduły muzyczne (Amiga, PC) | libxmp-lite 4.6.2 | MIT |
| `.nsf` `.spc` `.gbs` `.vgm` `.vgz` | muzyka z gier: NES, SNES, Game Boy, Sega | Game Music Emu 0.6.4, puff 2.3 (VGZ) | LGPL 2.1; emu2413: MIT; puff: zlib |
| `.sid` | muzyka z Commodore 64 (PSID, RSID; do 3 układów SID) | cRSID 1.0 (Hermit), przyspieszony | WTF (dowolne użycie) |

Ograniczenia: AAC tylko mono i stereo; APE Extra High i Insane oraz TTA 96 kHz się rwą (High gra). WMA Pro, Lossless, Voice i pliki z DRM nie są obsługiwane. Ograniczenia muzyki retro są niżej.

### Muzyka retro: moduły, Commodore 64 i gry

Te pliki nie zawierają nagranego dźwięku, tylko nuty i próbki albo program dla dawnego układu dźwiękowego. Radio odtwarza go na bieżąco, udając ten układ.

| Pliki | Skąd pochodzą | Dźwięk | Pamięć RAM na utwór | Obciążenie (bez cache) | Cisza po przewinięciu |
|---|---|---|---:|---:|---|
| `.mod` `.xm` `.s3m` `.it` | Amiga, PC | 44,1 kHz stereo | 105–665 KB | 4–12 % | zwykle 0,1–0,2 s |
| `.sid` | Commodore 64, do 3 układów SID | 44,1 kHz mono | 332–590 KB | 32–88 %, wyjątkowo ponad 100 % | do ok. 1,6 s |
| `.nsf` | NES / Famicom | 44,1 kHz stereo | 80–550 KB | 3–10 % | 0,3–0,7 s |
| `.spc` | SNES | 32 kHz stereo | 80–550 KB | 52–63 % | do ok. 2 s |
| `.gbs` | Game Boy | 44,1 kHz stereo | 80–550 KB | 3–11 % | 0,3–0,7 s |
| `.vgm` `.vgz` | Sega (PSG, YM2413, YM2612) | 44,1 kHz stereo | 80–550 KB | 1–63 %, zależnie od układu | w przód brak, w tył do ok. 1,7 s |

Zakres 80–550 KB dotyczy wszystkich formatów z gier razem.

- Działają wszystkie klawisze odtwarzacza: pauza, następny i poprzedni plik, początek utworu, przewijanie, granie losowe, a także wznowienie po powrocie z innego źródła.
- **Czas utworu:** z pliku, jeśli jest zapisany (moduły, SPC, VGM; pętla VGM gra dwa razy). Bez niego utwór gra 3 minuty, a SID i gry kończą się wcześniej po 8 s ciszy. Zapętlony utwór z gry jest na końcu wyciszany przez 5 s.
- **Pliki z wieloma utworami** (SID, NSF, GBS): gra tylko domyślny utwór.
- **Pliki `.vgz`** (spakowane VGM) są rozpakowywane do pamięci RAM.
- **Za duże pliki są pomijane.** Cały utwór musi zmieścić się w RAM. Moduły grają zwykle do 150–300 KB, większe zależnie od zawartości; największe VGM się nie mieszczą.
- **Nie grają:** SID w BASIC-u i pliki `MUS`; część plików NSF z dyskietek (FDS). Najcięższe pliki RSID się rwą.
- **Niesprawdzone, bo brakuje plików:** SID z 3 układami oraz NSF z dodatkowymi układami innymi niż FDS (VRC6, VRC7, Namco, MMC5, FME7).

### Obciążenie procesora

STM32H7A3, 280 MHz; najwyższe obciążenie w 8 s grania jednego zwykłego pliku (Speex 32 kHz, Opus i WMA 48 kHz, pozostałe 44,1 kHz), pomiar 2026-12-31, muzyka retro 2027-01-01. W próbach z tabeli nie było przerw w dźwięku, oprócz najcięższego SID bez cache. Obecny firmware działa bez pamięci cache; kolumny z cache to próba, włączenie jest planowane.

**Audio**

| Format         | Bez cache | I-Cache | I + D-Cache |
|:---------------|----------:|--------:|------------:|
| AAC            |      15 % |    11 % |         5 % |
| ALAC           |      41 % |    17 % |        12 % |
| APE            |      52 % |    37 % |        20 % |
| FLAC           |      12 % |    11 % |         6 % |
| HE-AAC         |      31 % |    21 % |         9 % |
| M4A (AAC)      |      17 % |    12 % |         6 % |
| MIDI           |      39 % |    20 % |        10 % |
| MP3            |      20 % |    15 % |         6 % |
| Musepack SV7   |      16 % |    13 % |         6 % |
| OGG Vorbis     |      20 % |    15 % |         6 % |
| Opus           |      41 % |    27 % |        12 % |
| Speex          |      17 % |    13 % |         6 % |
| TTA            |      41 % |    32 % |        15 % |
| WavPack        |      23 % |    15 % |         9 % |
| WMA v2         |      24 % |    16 % |        10 % |

**Retro**

| Format         | Bez cache | I-Cache | I + D-Cache |
|:---------------|----------:|--------:|------------:|
| GBS            |      11 % |     7 % |         3 % |
| IT             |       7 % |     4 % |         1 % |
| MOD            |       7 % |     4 % |         2 % |
| NSF            |       9 % |     5 % |         2 % |
| S3M            |       8 % |     5 % |         2 % |
| SID 1 układ    |      37 % |    22 % |        10 % |
| SID 2 układy   |      68 % |    39 % |        17 % |
| SID najcięższy |     124 % |    77 % |        31 % |
| SPC            |      63 % |    35 % |        14 % |
| VGM (YM2413)   |      56 % |    34 % |        15 % |
| VGM (YM2612)   |      56 % |    42 % |        16 % |
| XM             |      18 % |    10 % |         4 % |

SID najcięższy to `Arkanoid` (RSID): bez cache się rwie, z samym I-Cache gra bez przerw.

Teksty licencji są w katalogach bibliotek: `02_Firmware/02_STM32/Radio_main/Middlewares/Third_Party/`.

## Odtwarzacz Bluetooth (ESP32)

Stan na 2027-01-01: gotowy. Radio odbiera muzykę z telefonu i steruje nim klawiszami.

### Sprzęt i oprogramowanie

| Element              | Użyte w projekcie                                                      |
|:---------------------|:-----------------------------------------------------------------------|
| Mikrokontroler       | ESP32 (2 rdzenie Xtensa LX6, 160 MHz), płytka ESP32-DevKitC, 4 MB flash |
| Stos Bluetooth       | Bluedroid z ESP-IDF 5.2.8, tylko Bluetooth Classic (bez BLE)           |
| Profile              | A2DP Sink (dźwięk), AVRCP (sterowanie telefonem)                       |
| Kodek                | SBC, stereo, 16 bitów                                                  |
| Biblioteki           | ESP32-A2DP 1.8.8 (Apache 2.0), arduino-audio-tools 1.2.1 (GPLv3)       |
| Wyjście dźwięku      | I2S, wspólna szyna z STM32 i Si4689, przetwornik PCM5102               |
| Połączenie z STM32   | I2C: polecenia z menu, stan połączenia i odtwarzania                   |
| Nazwa w telefonie    | SileliS Radio                                                          |

### Funkcje

| Funkcja                    | Klawisz      |
|:---------------------------|:-------------|
| Pauza / graj dalej         | BUT3 krótko  |
| Następny utwór             | BUT4 krótko  |
| Poprzedni utwór            | BUT2 krótko  |
| Przewijanie w przód        | BUT4 długo   |
| Przewijanie w tył          | BUT2 długo   |

- Bluetooth działa tylko wtedy, gdy jest wybranym źródłem; poza tym radio jest niewidoczne dla telefonów.
- Pamięta 15 sparowanych telefonów; szesnasty zastępuje ten, który sparowano najdawniej. Połączenie zaczyna telefon, radio samo się nie łączy.
- Dioda stanu: zielona, gdy telefon jest połączony; miga na czerwono i zielono, gdy nie jest.
- Przy zmianie źródła i po utracie łącza z STM32 ESP32 zwalnia szynę I2S (piny w high-Z), żeby nie zakłócać innych źródeł.

Ograniczenia: tylko kodek SBC (bez AAC, aptX i LDAC); nie pokazuje tytułu utworu. Po szybkim wznowieniu muzyki na telefonie pierwsze naciśnięcie BUT3 może nie zadziałać. Raz zdarzyło się, że znany telefon trzeba było sparować od nowa.

Przez bibliotekę arduino-audio-tools cały program ESP32 jest na licencji GPLv3.

## Licencje

Licencja projektu jest w przygotowaniu; zasady poniżej to plan, a plik `LICENSE` jest jeszcze pusty. Do czasu jej opublikowania w sprawie użycia trzeba zapytać autora.

- **Użytek niekomercyjny:** bezpłatny.
- **Użycie komercyjne** sprzętu i firmware STM32: tylko za zgodą autora.
- **Firmware STM32:** freemium, czyli bezpłatna wersja podstawowa i funkcje płatne.
- **Firmware ESP32:** obecnie GPLv3 (wymaga tego użyta biblioteka) i obowiązują jej warunki; po jej zastąpieniu freemium, jak STM32.
- **Biblioteki innych autorów:** każda na własnej licencji, teksty w ich katalogach.

Szczegóły: [KONTEKST_LICENCJE.md](KONTEKST_LICENCJE.md), wykaz bibliotek: [KONTEKST_MONETYZACJA_PODPIS_Ed25519.md](KONTEKST_MONETYZACJA_PODPIS_Ed25519.md).
