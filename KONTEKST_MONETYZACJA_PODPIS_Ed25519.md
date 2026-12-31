# KONTEKST: Mustang Radio – monetyzacja, licencje, repo prywatne / publiczne

> Ustalenia z 2026-12-26. Oceny licencji to własne odczytanie tekstów, nie porada prawna – przed sprzedażą potwierdzić u prawnika.

> Licencja samego projektu (zasady, projekt tekstu, pytania): `KONTEKST_LICENCJE.md`.

> **Zmiana 2026-12-31:** ESP32 też ma być freemium, po usunięciu `arduino-audio-tools` (`KONTEKST_LICENCJE.md` 3a). Opis ESP32 jako open source niżej (pkt 1, 1a) obowiązuje tylko do tego czasu.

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
- **OBOWIĄZKOWO przed każdą decyzją, co będzie `.cpp`, a co `.o` / `.a` (użytkownik 2026-12-29): zapoznać się z licencjami WSZYSTKICH bibliotek, których ten plik używa albo z którymi jest linkowany** – pkt 4a, a potem pełny tekst licencji w źródle biblioteki. Kolejność:
  1. wypisać biblioteki dołączane przez plik (`#include`, także pośrednio) i kod z nich skopiowany;
  2. dla każdej sprawdzić w pkt 4a: czy plik może być zamknięty, co dołączyć, co udostępnić;
  3. GPL w pliku albo w całym programie → `.o` NIE wolno; brak licencji lub niejasna → nie publikować;
  4. decyzję i powód wpisać do tabeli podziału (powstanie razem ze skryptem publikującym); skrypt sprawdza komplet licencji (pkt 3 automatu);
  5. przed sprzedażą całość potwierdzić u prawnika.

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
| PacketVideo aacdec (STM32, `Middlewares/Third_Party/pvaac`) | Apache 2.0; w części plików także nota ISO/IEC MPEG | OK, bez obowiązku pokazywania kodu; do programu dołączyć tekst Apache 2.0 i `NOTICE`, not w plikach nie usuwać; nota ISO: darmowo tylko w produktach zgodnych z MPEG. **Patenty na AAC / HE-AAC to osobna sprawa – licencja kodu ich nie obejmuje; sprawdzić przed sprzedażą.** Android 4.0, commit `df331873`; trzy pliki zmienione i oznaczone na początku (`get_tns.cpp`, `extractframeinfo.cpp`, `sbr_reset_dec.cpp`), reszta bez zmian |
| Apple ALAC (STM32, `Middlewares/Third_Party/alac`) | Apache 2.0 | OK; `LICENSE` w katalogu; tylko dekoder, commit `c38887c5`, pliki bez zmian; tekst licencji dołączyć do programu |
| libopus (STM32, `Middlewares/Third_Party/opus`) | BSD (Xiph.Org i inni) | OK; `COPYING` w katalogu, patenty bezpłatne (opis tamże); tylko pliki dekodera, bez zmian, commit `02ba31e1`; tekst licencji dołączyć do programu |
| Sonivox EAS (STM32, `Middlewares/Third_Party/sonivox`) | Apache 2.0 | OK, także dane brzmień (nagłówki plików `wt_*.c`); `LICENSE` i `NOTICE` w katalogu, commit `86bd0734`, pliki autorów bez zmian; `eas_options.h`, `eas_version.h`, `eas_visibility.h` nasze; tekst licencji i NOTICE dołączyć do programu |
| WavPack (STM32, `Middlewares/Third_Party/wavpack`) | BSD 3-Clause | OK; `COPYING` w katalogu, commit `1ee7bb75`, tylko pliki dekodera; zmieniony i oznaczony `unpack_seek.c`; tekst licencji dołączyć do programu |
| Musepack libmpcdec r495 (STM32, `Middlewares/Third_Party/musepack`) | BSD 3-Clause | OK; `COPYING` w katalogu; `common/crc32.c` – wzorcowy kod ze specyfikacji PNG (W3C); zmienione i oznaczone: `internal.h`, `mpc_demux.c`, `mpc_bits_reader.h`; tekst licencji dołączyć do programu |
| libtta 1.2 (STM32, `Middlewares/Third_Party/libtta`) | BSD 3-Clause (True Audio Software 2004) | OK; tekst licencji jest w nagłówku każdego pliku; kopia z Rockboxa, bez jego plików GPL; zmienione i oznaczone: `ttadec.c`, `ttalib.h`, `filter.h`. NIE brać nowszej libtta (LGPL) ani libttaR (GPL 3) |
| libxmp-lite 4.6.2 (STM32, `Middlewares/Third_Party/libxmp-lite`) | MIT (Claudio Matsuoka, Hipolito Carraro Jr) | OK; pliki bez zmian, tylko potrzebne; `xmp.h` skopiowany do katalogu biblioteki i do `loaders/`. Tekst licencji: `README` i nagłówki plików. Pełny libxmp nie jest potrzebny |
| cRSID 1.0 (STM32, `Middlewares/Third_Party/crsid`; kopia z projektu Rockbox) | WTF (Hermit – Mihaly Horvath): wolno wszystko, autor prosi o podanie nazwiska | OK; pliki `C64/{CPU,CIA,SID,C64}.c`, `libcRSIDc64.h`, `libcRSID.c` zmienione przez nas (przyspieszenie, pamięć na czas grania), opis zmian na początku plików. Tekst licencji: `README.txt` |
| Game Music Emu 0.6.4 (STM32, `Middlewares/Third_Party/game-music-emu`) | LGPL 2.1 lub nowsza (Shay Green i inni); `gme/ext/emu2413` – MIT (Mitsutaka Okazaki) | LGPL jak przy innych bibliotekach LGPL w tej tabeli; **bez emulatora YM2612 z MAME (GPL)**, jest `Ym2612_GENS`. Część plików zmieniona przez nas, opis na początku plików. Teksty: `license.txt`, `gme/ext/LICENSE` |
| puff 2.3 (STM32, `Middlewares/Third_Party/puff`; z zlib 1.3.1) | zlib (Mark Adler) | OK, bez zmian; tekst licencji w `puff.h` |
| libspeex (STM32, `Middlewares/Third_Party/speex`, https://github.com/xiph/speex, commit `09b569d1`) | BSD 3-Clause (Xiph.Org) | OK; `COPYING` w katalogu; pliki biblioteki niezmienione, nasz jest tylko `include/speex/speex_config_types.h` |
| Monkey's Audio (STM32, `Middlewares/Third_Party/monkeysaudio`) | BSD 3-Clause (Matthew T. Ashland) | OK; `License.txt` w katalogu; `apeDecoder.c/.h` to nasz dekoder w C napisany na podstawie SDK 13.74, oznaczony na początku plików; tekst licencji dołączyć do programu. NIE brać dekoderów APE z Rockboxa ani `ffmpeg` (GPL / LGPL) |
| **FFmpeg, dekoder WMA (STM32, `Middlewares/Third_Party/ffmpeg_wma`)** | **LGPL 2.1 lub nowsza** | n7.1; `COPYING.LGPLv2.1` w katalogu. Bez zmian: `wma_common.h`, `wma_freqs.c/.h`, `wmadata.h`; zmienione i oznaczone z datą: `wma.c`, `wma.h`, `wmadec.c`, `wma_common.c`, `aactab.c`; nasze, na tej samej licencji: `ffmpeg_compat.*`, `wmaDecoder.*`. **Dopóki katalog jest w programie, obowiązują warunki z pkt 5 dla CAŁEGO programu STM32** (wszystkie `.o`, źródła dekodera). Wersja bez nich: usunąć katalog |
| Tremor (STM32, `Middlewares/Third_Party/tremor`) | BSD (Xiph.Org) | OK; `COPYING` w katalogu; commit `820fb323`, pliki bez zmian; tekst licencji dołączyć też do programu w postaci binarnej |
| libogg (STM32, `Middlewares/Third_Party/libogg`) | BSD (Xiph.Org) | jak Tremor; commit `06a5e026`; `config_types.h` nasz |
| dr_flac (STM32, `Middlewares/Third_Party/dr_libs`) | domena publiczna albo MIT-0 | OK; ten sam `LICENSE` co dr_wav; v0.13.5, commit `dfbebc36`, pliki bez zmian |
| dr_wav (STM32, `Middlewares/Third_Party/dr_libs`) | domena publiczna albo MIT-0 | OK; `LICENSE` w katalogu; v0.14.7, commit `dfbebc36`, pliki bez zmian |
| FreeRTOS (STM32) | MIT | OK |
| FatFs | własna, w stylu BSD | OK |
| USB Host (ST) | SLA0044 | tylko na układach ST; pkt 5 zabrania obejmowania jej licencją open source → własnej licencji repo nie rozciągać na ten katalog; wyklucza też GPL w STM32 |
| HAL (STM32H7) | BSD-3 | `LICENSE.txt`: BSD-3, gdy nie ma pliku `Package_license`; w repo go nie znaleziono (szukane w `Drivers`, `Middlewares`) |
| CMSIS, CMSIS-RTOS2 (`cmsis_os2`) | Apache 2.0 | |
| stary odtwarzacz F4 w `02_Firmware/02_STM32/testowe/old` | zawiera Helix (RPSL) | nie kopiować do repo publicznego |

- Plik `LICENSE` w repo jest pusty → formalnie nikt nie ma praw do kodu. Licencję własnego kodu wybrać przed utworzeniem repo publicznego.

### 4b. Kodeki STM32 – co zrobić, żeby zachować zgodność z licencjami (2026-12-30)
Kodeki poza WMA i muzyką z gier (LGPL, warunki w pkt 5; dla Game Music Emu takie same: źródła biblioteki z naszymi zmianami i wszystkie `.o`) pozwalają zamknąć nasz kod w `.o` (także Ed25519) i sprzedawać radio. Nie trzeba pokazywać naszych źródeł. Trzeba natomiast:

**W repo (źródła):**
1. Nie usuwać plików licencji (`LICENSE`, `COPYING`, `NOTICE`, `License.txt`, `AUTHORS`) ani nagłówków w plikach bibliotek.
2. Zmieniony plik biblioteki oznaczyć na początku: co i kiedy zmieniono (Apache 2.0 tego wymaga, w pozostałych robimy tak samo).
3. Własnej licencji repo nie rozciągać na `Middlewares/Third_Party/`: każda biblioteka zostaje na swojej.

**Przy samym programie (plik firmware, sprzedane radio) – JESZCZE NIEZROBIONE:** przygotować plik `THIRD_PARTY_LICENSES` i dać go z firmware oraz w instrukcji albo na stronie wskazanej w menu „o radiu”. Zawartość:

| Biblioteka | Formaty | Co wpisać |
|---|---|---|
| `opus`, `tremor`, `libogg`, `speex` | Opus, OGG Vorbis, Speex | autorzy i pełny tekst BSD z `COPYING` |
| `wavpack`, `musepack` | WavPack, Musepack | autorzy i pełny tekst BSD z `COPYING` |
| `libtta` | TTA | autorzy i tekst BSD z nagłówka `ttadec.c` (osobnego pliku nie ma) |
| `libxmp-lite` | MOD, XM, S3M, IT | autorzy i tekst MIT z `README` |
| `crsid` | SID | autor (Hermit – Mihaly Horvath) i `README.txt` |
| `game-music-emu` | NSF, SPC, GBS, VGM, VGZ | tekst LGPL 2.1 (`license.txt`), informacja o użyciu, źródła i wszystkie `.o` – pkt 5; emu2413: `gme/ext/LICENSE` (MIT) |
| `puff` | VGZ | autor (Mark Adler) i licencja z `puff.h` |
| `monkeysaudio` | APE | autor i tekst BSD z `License.txt` |
| `alac` | ALAC | tekst Apache 2.0 (`LICENSE`) |
| `sonivox` | MIDI | tekst Apache 2.0 i `NOTICE` |
| `pvaac` | AAC, M4A | tekst Apache 2.0, `NOTICE` i informacja, które 3 pliki zmieniono |
| `ffmpeg_wma` | WMA | tekst LGPL 2.1, wyraźna informacja o użyciu FFmpeg, źródła i wszystkie `.o` – pkt 5 |
| `minimp3`, `dr_libs` | MP3, WAV, FLAC | nic nie trzeba (CC0, domena publiczna / MIT-0); autorów i tak wpisać |

- BSD 3-Clause: nie reklamować radia nazwami autorów bibliotek.
- **Patenty:** licencje kodu nie dają praw do patentów na AAC / HE-AAC. Sprawdzić przed sprzedażą; w razie kłopotu usunąć `pvaac` (znikają AAC i M4A, także ALAC w M4A).
- WMA: warunki w pkt 5. To nie jest porada prawna.

**Usunięcie biblioteki = kodek znika z programu.** Sprawdzone 2026-12-30 pełną kompilacją (Clean): bez każdej z 13 bibliotek osobno i bez wszystkich naraz, 0 błędów. Lista, co znika: `KONTEKST_MP3.md` 9.12. **Samo usunięcie z repo nie kasuje historii gita:** stare wersje nadal zawierają bibliotekę, dlatego repo publiczne ma mieć nową historię (pkt 2).

## 4a. Wymagania licencji – co wolno zamknąć w `.o` i co trzeba dołączyć
Skrót do pracy, nie zastępuje tekstu licencji. Sprawdzone w tekstach 2026-12-29: FDK-AAC (`NOTICE`), LGPL 2.1 pkt 6, SLA0044, FatFs, FreeRTOS. Pozostałe wiersze to ogólnie znane warunki: tekst przeczytać przy dodawaniu biblioteki. „Nasz kod” = własne pliki, które używają biblioteki.

| Licencja | Nasz kod w `.o` | Biblioteka w `.o` | Obowiązki przy przekazaniu programu (także samego firmware) |
|---|---|---|---|
| CC0, public domain, MIT-0, WTFPL | tak | tak | żadne; autora i tak wpisać do wykazu |
| MIT | tak | tak | dołączyć informację o autorach i tekst licencji |
| BSD-2 / BSD-3 | tak | tak | jak MIT, przy wersji binarnej w dokumentacji; BSD-3: nie reklamować się nazwą autorów |
| FatFs | tak | tak | tekst licencji zostaje w źródłach; przy samej wersji binarnej brak obowiązku |
| Apache 2.0 | tak | tak | tekst licencji, `NOTICE` (jeśli jest), oznaczone zmienione pliki, zachowane informacje o autorach; daje prawa do patentów autorów kodu |
| SLA0044 (USB Host ST) | tak | tak | tylko na układach ST; NIE obejmować licencją open source (pkt 5 licencji) – w repo publicznym katalog zostaje na SLA0044; tekst licencji w źródłach |
| FDK-AAC | tak | tak, ale źródła trzeba udostępnić | pełny tekst licencji w dokumentacji; bezpłatnie dać kompletne źródła dekodera ze zmianami; zmiany oznaczyć z datą i zmienić nazwę na „Third-Party Modified Version of the Fraunhofer FDK AAC Codec Library for Android”; nie pobierać opłat licencyjnych za sam dekoder; nie reklamować się nazwą Fraunhofer. **BEZ praw do patentów: licencja pozwala używać go tylko w zakresie objętym odpowiednimi licencjami patentowymi** → wyjaśnić przed sprzedażą |
| LGPL 2.1 (WMA z FFmpeg, Game Music Emu) | tak, ale **te `.o` trzeba przekazać odbiorcy** | nie: źródła biblioteki ze zmianami są obowiązkowe | wyraźna informacja o użyciu, tekst licencji; wszystko, co potrzebne do ponownego linkowania ze zmienioną biblioteką (`.o` / `.a`, skrypt linkera, opcje); nasza licencja musi pozwalać na zmiany na własny użytek i analizę kodu do ich debugowania; nie blokować wgrania takiej wersji (RDP, podpis firmware) |
| GPLv3 (`arduino-audio-tools`, ESP32) | **NIE** | **NIE** | źródła całego programu na GPLv3, sposób budowania; w sprzęcie dla konsumentów także możliwość wgrania własnej wersji |
| RPSL (Helix), GPL w STM32 | – | – | nie używać (pkt 1) |
| brak licencji / nieznana | **NIE** | **NIE** | nie publikować i nie przekazywać |

**Wnioski dla podziału STM32:**
- Przy obecnych bibliotekach STM32 własne pliki można zamknąć w `.o`. Obowiązkiem jest wykaz licencji.
- FDK-AAC: klasa kodeka może być zamknięta, źródła samego FDK muszą być dostępne.
- WMA na LGPL działa na CAŁY program STM32, nie tylko na kodek: trzeba przekazać pliki `.o` także części płatnych, żeby dało się go ponownie zlinkować. Lista warunków: pkt 5 „Co spełnić, żeby użyć WMA z FFmpeg”. Najprościej: wersja sprzedawana bez WMA (kompilacja warunkowa: `KONTEKST_MP3.md` 9.0).
- ESP32: nic nie może być w `.o`, także własny kod.
- Biblioteki spoza tabeli (np. MPL, CC BY-SA, licencje producentów układów, obrazy firmware Si4689) – najpierw dopisać wiersz, potem decydować.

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
| APE | Monkey's Audio SDK | BSD (od 2023); na STM32 gra poziom Normal, wyższe wymagają więcej procesora |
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
- **Stan 2026-12-31: WMA Standard jest w repo i gra na radiu** (`Third_Party/ffmpeg_wma`, FFmpeg, nie Rockbox). Przed sprzedażą zdecydować: spełnić warunki niżej albo usunąć katalog.

#### Co spełnić, żeby użyć WMA z FFmpeg (LGPL 2.1)
Plan użytkownika (2026-12-30): kodeki i klasy kodeków jawne (`.h`, `.c`, `.cpp`), zamknięta (`.o`) tylko część z Ed25519. Ten plan da się pogodzić z LGPL, jeśli przy każdym przekazaniu programu (repo, plik firmware, sprzedane radio):
1. **Źródła dekodera WMA** są dostępne w całości, z naszymi zmianami; zmienione pliki mają na początku informację o zmianie i datę, nagłówki autorów zostają.
2. **Tekst licencji** `COPYING.LGPLv2.1` leży w katalogu biblioteki, a dokumentacja radia (i „o radiu”) wyraźnie mówi, że program używa kodu FFmpeg na LGPL 2.1.
3. **Każdy, kto dostaje program, może go złożyć od nowa ze zmienionym dekoderem:** dostaje WSZYSTKIE zamknięte `.o` / `.a` (także Ed25519 i funkcje płatne) dokładnie z tej wersji, resztę źródeł, skrypt linkera, opcje i wersję kompilatora. Brak choćby jednego `.o` = warunek niespełniony. Klucza prywatnego Ed25519 NIE trzeba dawać.
4. **Nasza licencja** pozwala zmieniać program na własny użytek i analizować kod, żeby te zmiany debugować. Nie wolno tego zabronić także dla części w `.o`.
5. **Zmienioną wersję da się wgrać i uruchomić:** ostrożnie bez RDP poziomu 2 i bez podpisu, który blokuje obcy firmware (wprost wymaga tego dopiero LGPL 3, ale lepiej nie ryzykować). Podpis Ed25519, który tylko odblokowuje funkcje, nie przeszkadza.
6. **Tylko pliki na LGPL.** Sprawdzone w nagłówkach (FFmpeg n7.1, 2026-12-30), wszystkie LGPL 2.1 lub nowsza: `libavcodec/` `wma.c/.h`, `wmadec.c`, `wmadata.h`, `wma_common.c/.h`, `wma_freqs.c/.h`, `aactab.c`, `sinewin.h`, `sinewin_tablegen.h`; `libavformat/` `asfdec_f.c`, `asf.h`. Część FFmpeg jest na GPL – każdy następny plik sprawdzić osobno.
7. **Kompilacja warunkowa jak w innych kodekach:** własny katalog w `Middlewares/Third_Party/`, po jego usunięciu program buduje się bez WMA i powyższe warunki go nie dotyczą.
8. **Patenty** to osobna sprawa, LGPL ich nie załatwia – sprawdzić przed sprzedażą.

Skutek uboczny punktu 3: mając wszystkie `.o`, łatwiej złożyć program z pominięciem sprawdzania licencji. To nie jest porada prawna; przed sprzedażą pokazać prawnikowi.

#### Rockbox – czy pozwala na to samo: NIE
- **Rockbox jako całość jest na GPL (v2 lub nowsza):** program, który zawiera jego kod GPL, trzeba udostępnić w całości ze źródłami. Zamkniętego `.o` z Ed25519 być nie może.
- **Wyjątek – pojedyncze pliki na innej licencji** (decyduje nagłówek pliku): `libwma/wmadeci.c`, `wmadec.h`, `wmadata.h`, `lib/mdct.c/.h`, `lib/fft.h` są na LGPL i mają te same warunki co wyżej.
- **Na GPL, nie brać:** `libwma/wmafixed.c/.h`, `libasf/asf.c`, `lib/mdct_lookup.c`, `lib/fft-ffmpeg_arm.h`, `lib/fft-ffmpeg_cf.h`, `codecs/wma.c`. `wmadeci.c` ich używa, więc trzeba by je napisać samemu – dlatego prościej wziąć FFmpeg (sprawdzone w źródłach, commit `13a4ff18`).
