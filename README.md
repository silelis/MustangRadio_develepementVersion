#MustangRadio_develepementVersion

open-source software:
https://github.com/bakhshipoor/STM32H7-W25Q128-External-Loader/blob/main/LICENSE



## Odtwarzacz plików audio (STM32)

Stan na 2026-12-31, wersja rozwojowa. Źródło: karta SD. USB (pendrive) jeszcze niedostępne.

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

| Rozszerzenia | Format | Dekoder | Licencja dekodera |
|---|---|---|---|
| `.mp3` `.mp2` `.mp1` | MPEG Audio Layer III / II / I | minimp3 | CC0 |
| `.wav` `.aif` `.aiff` `.aifc` `.w64` | WAV, AIFF, Wave64 | dr_wav | domena publiczna / MIT-0 |
| `.flac` | FLAC | dr_flac | domena publiczna / MIT-0 |
| `.ogg` `.oga` | OGG Vorbis | Tremor + libogg | BSD |
| `.opus` | Opus | libopus + libogg | BSD |
| `.spx` | Speex | libspeex + libogg | BSD |
| `.aac` | AAC-LC, HE-AAC (ADTS) | PacketVideo aacdec | Apache 2.0 |
| `.m4a` `.m4b` `.mp4` | AAC i ALAC w MP4 (z filmu sam dźwięk) | PacketVideo aacdec, Apple ALAC | Apache 2.0 |
| `.mid` `.midi` `.rmi` | MIDI, wbudowane brzmienia | Sonivox EAS | Apache 2.0 |
| `.wv` | WavPack | libwavpack | BSD |
| `.mpc` | Musepack SV7 / SV8 | libmpcdec | BSD |
| `.tta` | True Audio (TTA1) | libtta 1.2 | BSD |
| `.ape` | Monkey's Audio 3.95 i nowsze | własny dekoder na podstawie Monkey's Audio SDK | BSD |
| `.wma` | WMA Standard (v1, v2) | FFmpeg | LGPL 2.1 |
| `.mod` `.xm` `.s3m` `.it` | moduły muzyczne (Amiga, PC) | libxmp-lite 4.6.2 | MIT |
| `.sid` | muzyka z Commodore 64 (PSID, RSID; do 3 układów SID) | cRSID 1.0 (Hermit), przyspieszony | WTF (dowolne użycie) |
| `.nsf` `.spc` `.gbs` `.vgm` `.vgz` | muzyka z gier: NES, SNES, Game Boy, Sega | Game Music Emu 0.6.4, puff 2.3 (VGZ) | LGPL 2.1; emu2413: MIT; puff: zlib |

Ograniczenia: AAC tylko mono i stereo; APE Extra High i Insane oraz TTA 96 kHz się rwą (High gra). WMA Pro, Lossless, Voice i pliki z DRM nie są obsługiwane. Moduły muzyczne rozpakowują się do pamięci RAM: grają te, które zajmują do ok. 700 KB (zwykle pliki do 150–300 KB), większe są pomijane. SID: gra domyślny utwór z pliku przez 3 minuty (plik nie ma zapisanego końca), najcięższe pliki RSID się rwą; pliki w BASIC-u i `MUS` nie są obsługiwane. Muzyka z gier: domyślny utwór z pliku, bez zapisanego czasu 3 minuty; plik musi zmieścić się w pamięci RAM (największe VGM są pomijane).

### Obciążenie procesora

STM32H7A3, 280 MHz; najwyższe obciążenie w 8 s grania jednego zwykłego pliku (Speex 32 kHz, Opus i WMA 48 kHz, pozostałe 44,1 kHz), pomiar 2026-12-31. We wszystkich próbach bez przerw w dźwięku. Obecny firmware działa bez pamięci cache; kolumny z cache to próba, włączenie jest planowane.

| Format       | Bez cache | I-Cache | I + D-Cache |
|:-------------|----------:|--------:|------------:|
| SID 2 układy |      68 % |       – |           – |
| VGM (YM2413) |      63 % |       – |           – |
| SPC          |      63 % |       – |           – |
| VGM (YM2612) |      59 % |       – |           – |
| APE          |      52 % |    37 % |        20 % |
| ALAC         |      41 % |    17 % |        12 % |
| Opus         |      41 % |    27 % |        12 % |
| TTA          |      41 % |    32 % |        15 % |
| MIDI         |      39 % |    20 % |        10 % |
| SID 1 układ  |      37 % |       – |           – |
| HE-AAC       |      31 % |    21 % |         9 % |
| WMA v2       |      24 % |    16 % |        10 % |
| WavPack      |      23 % |    15 % |         9 % |
| MP3          |      20 % |    15 % |         6 % |
| OGG Vorbis   |      20 % |    15 % |         6 % |
| M4A (AAC)    |      17 % |    12 % |         6 % |
| Speex        |      17 % |    13 % |         6 % |
| Musepack SV7 |      16 % |    13 % |         6 % |
| AAC          |      15 % |    11 % |         5 % |
| FLAC         |      12 % |    11 % |         6 % |
| XM (moduł)   |      12 % |       – |           – |
| GBS          |      11 % |       – |           – |
| NSF          |      10 % |       – |           – |

Teksty licencji są w katalogach bibliotek: `02_Firmware/02_STM32/Radio_main/Middlewares/Third_Party/`.

## Odtwarzacz Bluetooth (ESP32)

Stan na 2026-12-31: gotowy. Radio odbiera muzykę z telefonu i steruje nim klawiszami.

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
