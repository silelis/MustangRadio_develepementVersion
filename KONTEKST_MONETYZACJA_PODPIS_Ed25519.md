# KONTEKST: Mustang Radio – monetyzacja, licencje, repo prywatne / publiczne

> Ustalenia z 2026-12-26. Oceny licencji to własne odczytanie tekstów, nie porada prawna – przed sprzedażą potwierdzić u prawnika.

## 1. Cel (decyzje użytkownika)
- **Freemium:** wersja darmowa z ograniczeniami, po zapłacie pełna wersja odblokowana dla konkretnego radia (podpis Ed25519, pkt 3).
- **Docelowo dwa repo** (pkt 2): prywatne (praca) i publiczne, tworzone z niego automatycznie; część rzeczy w publicznym jako `.o` + `.h`.
- **ESP32 – w całości open source (GPLv3), STM32 – freemium**, część kodu jako `.o` (pkt 1a).
- **STM32: tylko biblioteki na „swobodnych” licencjach** (CC0, public domain, MIT, BSD, Apache 2.0) w firmware przekazywanym innym. Bez GPL (Rockbox) i RPSL (Helix).
- Do każdej użytej biblioteki **dopisywać jej licencję i autorów** (pkt 4).

## 1a. Podział licencji ESP32 / STM32 (decyzja użytkownika 2026-12-26)
| | ESP32 | STM32 |
|---|---|---|
| Licencja | GPLv3 (wymusza ją `arduino-audio-tools`) | własna, freemium |
| Kod | wszystkie źródła, także własne | część `.cpp`, część `.o` + `.h` |
| Sprawdzanie licencji, płatne funkcje | NIE – w otwartym kodzie każdy je usunie | TAK |

- Podstawa: dwa osobne programy na osobnych układach, wymiana danych po I2C (potwierdzić u prawnika przed sprzedażą).
- Licencja radia związana **tylko z ID STM32** – otwarty ESP32 mógłby podać dowolny numer.
- Bluetooth działa w ESP32 → słabo nadaje się na płatną funkcję.
- Przy sprzedaży konsumentom GPLv3 wymaga możliwości wgrania własnej wersji → nie blokować ESP32 (Secure Boot) bez przekazania potrzebnych kluczy.
- Wspólne pliki `main/common` (własne): w ESP32 na GPL, w STM32 na własnej licencji. Do STM32 nie przenosić kodu z `arduino-audio-tools`.
- Gdyby ESP32 miał być kiedyś zamknięty: zastąpić `I2SStream` własnym wyjściem na sterowniku I2S z ESP-IDF.

## 2. Dwa repozytoria
- **Stan dziś:** obecne repo jest PUBLICZNE; użytkownik z czasem je ukryje. Wszystko, co już tam jest, mogło zostać skopiowane – ukrycie działa tylko na przyszłość. Płatnych funkcji i klucza prywatnego nie dodawać, dopóki repo jest publiczne.
- **Repo publiczne = nowe, z czystą historią.** Nie robić go z obecnego: usunięte pliki `.cpp` zostają w historii gita.
- **Automat (np. GitHub Actions w repo prywatnym, uruchamiany tagiem wersji):**
  1. buduje firmware i pliki `.o` części zamkniętych (bez informacji debugowania – zawierają nazwy i ścieżki);
  2. kopiuje do repo publicznego tylko pliki z **listy dozwolonych** (nowy plik jest domyślnie prywatny);
  3. sprawdza, że kopia się kompiluje i linkuje, nie zawiera zakazanych plików ani kluczy, **część STM32** nie zawiera bibliotek GPL / RPSL (ESP32 jest na GPLv3 – pkt 1a), i ma komplet licencji;
  4. dopiero wtedy wysyła do repo publicznego.
- **Wdrożenie (ustalone 2026-12-26):** najpierw skrypt na komputerze użytkownika (ten sam kompilator, wynik do obejrzenia przed wysłaniem), potem ten sam skrypt w GitHub Actions po tagu wersji. Zwykłe commity niczego nie publikują; do publicznego trafia jeden commit na wersję. Zamknięte części jako `.a` + `.h`. Klucz prywatny Ed25519 nie bierze w tym udziału. Skrypt robić, gdy powstanie pierwsza zamknięta część.
- `.o` pasuje tylko do tego samego procesora, zgodnych opcji kompilatora i tych samych nagłówków – budować razem z publikowaną wersją. `.so` na STM32 nie działa. `.o` utrudnia podejrzenie kodu, nie uniemożliwia.
- **Podział:** jawne – sterowniki, diody, łącze I2C, dekodery; zamknięte – sprawdzanie licencji i funkcje płatne. Najmocniejszy wariant: w publicznym repo w ogóle nie ma funkcji płatnych, pełny firmware dostaje klient.
- Zasada już teraz: funkcje płatne pisać w osobnych plikach.

## 3. Freemium → pełna wersja: podpis Ed25519
- **Klucz prywatny** (32 B) tylko u użytkownika na komputerze – NIGDY w gicie, kopia w bezpiecznym miejscu. **Klucz publiczny** (32 B) w firmware, może być jawny.
- Podpisywane dane: `"MustangRadio"` + ID STM32 (96 bit, fabryczne) + lista odblokowanych funkcji. Podpis 64 B.
- **Przebieg:** klient podaje ID radia → program na komputerze tworzy `license.key` → klient wgrywa go na kartę SD → STM32 sprawdza podpis bez internetu i wysyła go do ESP32 do zapisu w NVS → przy każdym starcie STM32 pobiera go i sprawdza ponownie. Zły podpis = wersja darmowa.
- **Podpis w NVS ESP32 (ustalone 2026-12-26), sprawdza ZAWSZE STM32:** podpis 64 B + lista funkcji + wersja formatu ≈ 70 B → ok. 3 ramki I2C po 32 B (dane w kilku ramkach: `KONTEKST_NVS_ZAPISYWANIE_USTAWIEN.md`). Podpis nie jest tajny – może leżeć w otwartym ESP32. Do czasu odebrania (łącze UP) radio działa jak wersja darmowa. Wymiana ESP32 / skasowanie NVS → ponownie wgrać ten sam `license.key` z karty.
- **Tylko ID STM32**, bez ESP32 (pkt 1a). Wymiana STM32 unieważnia licencję → potrzebne wydanie nowej po naprawie.
- **Chroni przed:** podrobieniem, kopiowaniem do innego radia, dopisaniem funkcji. **Nie chroni przed** wycięciem sprawdzania z firmware – stąd podział z pkt 2. W sprzedawanych radiach dodatkowo RDP (STM32) – poziom 2 jest NIEODWRACALNY, najpierw próba na osobnej płytce.
- Biblioteka: **Monocypher** (BSD-2 / CC0 – sprawdzone).

## 4. Licencje bibliotek – co dopisywać
- Dla każdej biblioteki przy dodaniu: przeczytać licencję w JEJ źródle, zostawić plik licencji i nagłówki, dopisać wiersz tutaj oraz do przyszłego `THIRD_PARTY_LICENSES` (repo publiczne, instrukcja / menu „o radiu”).
- Apache 2.0: zaznaczyć zmienione pliki. BSD: tekst licencji także przy samym firmware (dokumentacja).

| Już w projekcie | Licencja | Uwagi |
|---|---|---|
| **arduino-audio-tools (ESP32)** | **GPLv3** | `I2SStream` jest używany w `bt_audio.cpp` → cały firmware ESP32 na GPLv3, źródła udostępniane (pkt 1a) |
| ESP32-A2DP, espressif__led_strip | Apache 2.0 | OK |
| minimp3 (STM32, `Middlewares/Third_Party/minimp3`) | CC0 | OK; dekoder MP3, commit `928adbca`, pliki bez zmian |
| FreeRTOS (STM32) | MIT | OK |
| FatFs | własna, w stylu BSD | OK |
| USB Host (ST) | SLA0044 | tylko na układach ST; pkt 5 zabrania obejmowania jej licencją open source → własnej licencji repo nie rozciągać na ten katalog; wyklucza też GPL w STM32 |
| HAL / CMSIS | do sprawdzenia (pliki `LICENSE.txt` w `Drivers`) | |
| stary odtwarzacz F4 w `02_Firmware/02_STM32/testowe/old` | zawiera Helix (RPSL) | nie kopiować do repo publicznego |

- Plik `LICENSE` w repo jest pusty → formalnie nikt nie ma praw do kodu. Licencję własnego kodu wybrać przed utworzeniem repo publicznego.

## 5. Dekodery – co z oferty Rockboxa jest gdzie indziej na swobodnej licencji
Licencje sprawdzone w źródłach 2026-12-26, chyba że zaznaczono inaczej.

| Format | Swobodny dekoder | Licencja |
|---|---|---|
| MP3, MP2, MP1 | minimp3 | CC0 |
| WAV, AIFF, Wave64 | dr_wav | public domain / MIT-0 |
| FLAC | dr_flac | public domain / MIT-0 |
| OGG Vorbis | stb_vorbis / Tremor | public domain, MIT / BSD |
| Opus | libopus | BSD |
| Speex | libspeex | BSD |
| ALAC | Apple ALAC | Apache 2.0 |
| MP4 / M4A (kontener) | minimp4 | CC0 |
| AAC, HE-AAC | FDK-AAC | własna: reszta kodu może być zamknięta, ale źródła dekodera ze zmianami udostępnić bezpłatnie; BEZ praw do patentów |
| WavPack | libwavpack | BSD |
| Musepack | libmpcdec | BSD |
| APE | Monkey's Audio SDK | BSD (od 2023); duże wymagania CPU, przeniesienie na STM32 niesprawdzone |
| TTA | libtta (kopia w Rockboxie) | BSD |
| MOD, XM, S3M, IT | libxmp | MIT |
| SID | cRSID (kopia w Rockboxie) | WTFPL |
| MIDI | Sonivox EAS (spoza Rockboxa) | Apache 2.0 – kod może być zamknięty; dołączyć licencję i `NOTICE`, oznaczyć zmienione pliki |
| MIDI (zapasowo) | TinySoundFont + TinyMidiLoader (spoza Rockboxa) | MIT wg README; bank SF2 ma osobną licencję |

**Tylko LGPL** (własny kod może być w `.o`, ale trzeba dać źródła biblioteki i pliki `.o` umożliwiające ponowne linkowanie): WMA, AC3, ATRAC3, Cook (RealAudio), Shorten, DSD – z FFmpeg; NSF, SPC, GBS, VGM, KSS, HES, AY, SAP – Game Music Emu.

**Nie znaleziono poza GPL / nie szukano dokładnie:** ADX, SMAF, VOX, SGC, VTX.

### WMA – wynik
- **Swobodnego dekodera WMA nie znaleziono**; znalezione pochodzą z FFmpeg (LGPL 2.1+).
- **Możliwa droga na LGPL:** FFmpeg `wmadec.c` (Standard), `wmaprodec.c` (Pro), `wmalosslessdec.c` (Lossless) albo stałoprzecinkowy `libwma/wmadeci.c` z Rockboxa, który też jest na LGPL.
- Z Rockboxa NIE brać: `wmafixed.c/.h`, `libasf/asf.c`, `codecs/wma.c` – są na GPL. Matematykę stałoprzecinkową i parser kontenera ASF napisać samemu.
- Do tego możliwe patenty (WMA należy do Microsoftu). **Decyzja do podjęcia na końcu:** port LGPL albo brak WMA (konwersja plików na komputerze).
