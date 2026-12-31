# KONTEKST: Mustang Radio – External Loader QSPI (W25Q128JV) dla STM32H7A3RIT6

> **Dla Claude:** przeczytaj cały plik, zanim cokolwiek zrobisz. Zakres: (1) przeniesienie gotowego External Loadera z `testowe/STM32H7-W25Q128-External-Loader-main` (STM32H7B0VBT6) na nasz STM32H7A3RIT6 (LQFP64), (2) obrazy Si468x rev 026 w QSPI, (3) miejsce na klucz licencji.
> Zasady pracy jak w `KONTEKST_I2C.md`, sekcja 0: plan → krok (co i dlaczego + diff z nr linii) → akceptacja → zmiana → test na sprzęcie.
> Stan na: **2026-12-16**. Nic jeszcze nie zostało zrobione – jest tylko plan (ten plik). Ustalenia z rozmowy 2026-12-16 – pkt 1.

---

## 1. Cel i ustalenia (2026-12-16)

- **Po co QSPI:** przechowywanie **obrazów firmware Si468x rev 026** (`02_Firmware/04_si468x/rev 026`, razem ok. 1,6 MB – pkt 6) oraz, w osobnym bloku, **klucza licencji** (pkt 7). Zapas na obrazy innych tunerów (`Kontekst_FM_AM_DAB_firmware.md`).
- **Loader:** plik `.stldr`, dzięki któremu STM32CubeProgrammer (GUI i CLI) oraz debugger STM32CubeIDE (ST-LINK) zapisują / kasują / weryfikują QSPI pod `0x90000000`.
- **Kod `Radio_main` zostaje w wewnętrznym flashu, w QSPI tylko dane. Bootloadera NIE robimy** (rozważony i odrzucony 2026-12-16: wariant „w wewnętrznym flashu tylko bootloader, aplikacja w QSPI / XIP” – wolniejsze wykonywanie przy chybieniach I-Cache, tylko 8 pułapek sprzętowych, aplikacja nie mogłaby zmieniać zegarów ani OCTOSPI, wolny start debugowania; sens miałby dopiero przy przejściu na H7B0 ze 128 KB flasha). Bootloader do aktualizacji bez programatora – osobny temat.
- **Wydajność:** dane w QSPI nie spowalniają aplikacji – kod i przerwania wykonują się z wewnętrznego flasha, włączony memory-mapped nic nie kosztuje, a czytanie obrazu (QSPI ≈ 46 MB/s przy 93 MHz) jest tysiące razy szybsze niż wysyłanie go do Si468x po I2C (100 kHz ≈ 12 KB/s, ok. 48 s na obraz – wąskie gardło to I2C, nie pamięć).
- **Ostateczne wgrywanie jednym poleceniem:** Release `.elf` zawiera program (`0x08…`) i obrazy (`0x90…`); CubeProgrammer z `-el` rozdziela je według adresów (pkt 6.3). Debug `.elf` bez obrazów – start debugowania się nie wydłuża.
- **Wgranie firmware nie kasuje reszty QSPI:** loader kasuje tylko bloki 64 KB, do których pisze. Warunki: rozłączne obszary wyrównane do 64 KB, ograniczona długość regionu w linkerze, nigdy pełne kasowanie (pkt 6.1).
- Loader działa niezależnie od `Radio_main`: osobny projekt, bez FreeRTOS, kod w AXI SRAM.
- **Kto konfiguruje QSPI:** loader konfiguruje OCTOSPI tylko na czas programowania (CubeProgrammer wgrywa go do RAM i wywołuje jego funkcje; po resecie MCU nie zostaje po nim ślad). W trakcie normalnej pracy OCTOSPI i tryb memory-mapped musi skonfigurować **sama aplikacja `Radio_main`** (krok 6), bo bootloadera nie ma. Ustawienia (piny, prescaler, tryb) w aplikacji i w loaderze ustawia się niezależnie, ale muszą pasować do tego samego układu flash. Wyjątek: QE (Quad Enable) loader zapisuje w rejestrze nieulotnym układu (pkt 4.1), więc ten bit zostaje.

## 2. Sprzęt (sprawdzone 2026-12-16)

| | |
|---|---|
| MCU | STM32H7A3RIT6, LQFP64 (`Radio_main.ioc`: `Mcu.Package=LQFP64`) |
| Flash QSPI | **W25Q128JVS** (16 MB, sektor 4 KB / blok 64 KB, strona 256 B, max 133 MHz) – ten sam co w przykładzie |
| Schemat | `01 Hardware - developement/08 All_togother/08 All_togother.kicad_sch` (etykiety `QSPI_*`) |
| Zasilanie rdzenia | `PWR_LDO_SUPPLY` (jak w `Radio_main`, `main.c:166`) – **w loaderze musi być to samo** (zła konfiguracja zasilania H7 może zablokować układ) |

### Piny (schemat + baza CubeMX `STM32H7A3R(G-I)Tx.xml` / `GPIO-STM32H7A2_gpio_v1_0_Modes.xml`)

| Sygnał | Pin H7A3 (nr nóżki) | AF | Przykład H7B0 (dla porównania) |
|---|---|---|---|
| CLK  | **PA3** (17)  | AF3  `GPIO_AF3_OCTOSPIM_P1`  | PB2 |
| NCS  | **PB10** (29) | AF9  `GPIO_AF9_OCTOSPIM_P1`  | PC11 |
| IO0  | **PC3** (11)  | AF9  | PC3_C |
| IO1  | **PB0** (26)  | AF11 `GPIO_AF11_OCTOSPIM_P1` | PD12 |
| IO2  | **PC2** (10)  | AF9  | PA7 |
| IO3  | **PA1** (15)  | AF9  | PA6 |

- Wszystkie na **porcie 1 OCTOSPIM** (P1, IO[3:0] = Port1 Low) → `ClkPort = 1`, `NCSPort = 1`, `IOLowPort = HAL_OSPIM_IOPORT_1_LOW` – tak samo jak w przykładzie.
- W LQFP64 to zwykłe **PC2 / PC3** (nie `_C`) – przełączniki analogowe (`HAL_SYSCFG_AnalogSwitchConfig`) nas nie dotyczą.
- W `Radio_main` te piny są dziś wolne (OCTOSPI nieużywany, `HAL_OSPI_MODULE_ENABLED` zakomentowane).
- GPIO: `Very High` speed, bez pull-up/down (jak w przykładzie). Do rozważenia w teście: pull-up na NCS, jeśli będą problemy po resecie.

## 3. Ustawienia CubeMX dla nowego projektu (STM32H7A3RITx)

**Projekt:** STM32CubeIDE → *File → New → STM32 Project* → `STM32H7A3RITx` → nazwa `W25Q128_ExternalLoader`, C, Executable, STM32Cube. Lokalizacja: `02_Firmware/02_STM32/W25Q128_ExternalLoader/` (do potwierdzenia).

### 3.1 System Core
| Pozycja | Ustawienie |
|---|---|
| SYS → Debug | **Serial Wire** (PA13/PA14) |
| SYS → Timebase Source | **SysTick** (bez FreeRTOS; HAL_Delay w sterowniku używa SysTick) |
| RCC → HSE / LSE | **Disable** (loader niezależny od kwarcu) |
| CORTEX_M7 | I-Cache, D-Cache, MPU – **wyłączone** (loader i tak nie wywołuje `main()`; nie komplikujemy) |
| GPIO | tylko piny OCTOSPI (ustawiane przez OCTOSPI1) |

### 3.2 Zasilanie (RCC → Power Parameters / Clock Configuration)
| Pozycja | Ustawienie |
|---|---|
| Power Regulator / Supply Source | **PWR_LDO_SUPPLY** |
| Voltage Scaling | domyślne (VOS3 wystarcza dla 64 MHz) – CubeMX sam dobierze `FLASH_LATENCY` |

### 3.3 Clock Configuration – wariant zalecany: HSI bez PLL
| Pozycja | Wartość |
|---|---|
| HSI | 64 MHz (`HSI_DIV1`) |
| System Clock Mux | **HSI** (PLL1 wyłączony) |
| SYSCLK / HCLK (CPU, AXI) | 64 MHz |
| APB1–APB4 | /1 lub /2 – bez znaczenia |
| **OCTOSPI clock mux** | **HCLK3 (D1HCLK)** = 64 MHz (`RCC_OSPICLKSOURCE_D1HCLK`, jak w przykładzie) |

Powód: prosto i bezpiecznie (bez PLL, bez VOS0). Zapis/kasowanie i tak ogranicza czas pracy samego flasha, nie zegar.

> Uwaga, gdyby użyć zegara z `Radio_main` (HSI → PLL, 280 MHz): wtedy `ClockPrescaler = 2` daje **140 MHz > 133 MHz** (za dużo dla W25Q128JV) – trzeba by `ClockPrescaler = 3` (≈ 93 MHz). To samo trzeba będzie uwzględnić w kroku 6 (`Radio_main`).

### 3.4 Connectivity → OCTOSPI1
| Pozycja | Wartość |
|---|---|
| Mode | **Quad SPI** |
| Port | Clock **Port 1 CLK**, Chip Select **Port 1 NCS**, Data[3:0] **Port 1 IOLow** |
| Piny | jak w tabeli z pkt 2 (po wybraniu Quad SPI sprawdzić w *Pinout view*, czy CubeMX wybrał PA3/PB10/PC3/PB0/PC2/PA1 – jeśli inne, przeklikać ręcznie) |
| Fifo Threshold | 1 |
| Dual Quad mode | Disable |
| Memory Type | **Micron** (`HAL_OSPI_MEMTYPE_MICRON`, jak w przykładzie) |
| Device Size | **24** (2^24 = 16 MB) |
| Chip Select High Time | **8** |
| Free Running Clock | Disable |
| Clock Mode | Low (mode 0) |
| Wrap Size | Not supported |
| **Clock Prescaler** | **1** przy 64 MHz (OCTOSPI = 64 MHz) – przy innym zegarze dobrać tak, aby ≤ 133 MHz |
| Sample Shifting | **Half cycle** |
| Delay Hold Quarter Cycle | Disable |
| Chip Select Boundary | 0 |
| Delay Block | Bypassed |
| Max Transfer / Refresh | 0 / 0 |

### 3.5 Project Manager
| Pozycja | Ustawienie |
|---|---|
| Code Generator → *Generate peripheral initialization as a pair of '.c/.h' files per peripheral* | **TAK** (potrzebne `octospi.c/.h`, `gpio.c/.h` – `Loader_Src.c` i `W25Q128.c` z nich korzystają) |
| Heap / Stack | 0x200 / 0x400 (jak w `linker.ld` przykładu) |
| Advanced Settings → `SystemClock_Config` | **nie static** (domyślnie nie jest; `Loader_Src.c` woła ją przez `extern`) |
| Advanced Settings → `MX_GPIO_Init`, `MX_OCTOSPI1_Init` | Do Not Generate Function Call = nie ma znaczenia (loader nie używa `main()`), ale funkcje muszą powstać i nie być static |

## 4. Pliki przenoszone z przykładu

Źródło: `02_Firmware/02_STM32/testowe/STM32H7-W25Q128-External-Loader-main/` (zostaje nietknięte jako wzorzec).

| Plik | Co z nim |
|---|---|
| `Core/Src/W25Q128.c`, `Core/Inc/W25Q128.h` | bez zmian (sterownik: reset, QE, zapis Quad 0x32, odczyt Quad 0xEB, memory-mapped, kasowanie bloków 64 KB) |
| `Core/Src/Loader_Src.c`, `Core/Inc/Loader_Src.h` | bez zmian merytorycznych – `SCB->VTOR = 0x24000000 \| 0x200` pasuje (AXI SRAM H7A3 też od `0x24000000`); `__HAL_RCC_OSPI1_FORCE_RESET` jest w HAL H7A3 |
| `Core/Src/Dev_Inf.c`, `Core/Inc/Dev_Inf.h` | zmiana tylko nazwy: `"W25Q128_STM32H7B0VBT6"` → `"W25Q128_MustangRadio_H7A3"` (nazwa widoczna w CubeProgrammer) |
| `linker.ld` | bez zmian (RAM_D1 od `0x24000004`, segmenty `Loader` + `SgInfo` z `.Dev_info`) |
| `octospi.c`, `gpio.c`, `main.c`, `stm32h7xx_hal_msp.c`, startup, HAL | **nie** kopiować – generuje CubeMX dla H7A3 |

### 4.1 Uwaga do sterownika (zgłoszone, NIE poprawiane – do decyzji)
`W25Q128_Write_Status_Registers()` wysyła `0x50` (Volatile SR Write Enable), a potem `W25Q128_OSPI_WriteEnable()` (`0x06`) przed `Write SR`. Według karty Winbond `0x06` przed `Write SR` oznacza zapis **nieulotny** – a `W25Q128_OCTO_SPI_Init()` (wołane w każdym `Write` / `SectorErase` / `Verify`) za każdym razem przepisuje SR1–SR3. Skutek: zużywanie rejestrów statusu (ograniczona liczba cykli). Do sprawdzenia w karcie katalogowej i ewentualnej poprawki po uruchomieniu loadera (np. zapis SR tylko gdy QE = 0).

## 5. Ustawienia projektu w CubeIDE (wg README przykładu)

1. *Properties → C/C++ Build → Settings → MCU GCC Linker → General*: Linker Script = **`linker.ld`** (z przykładu, nie wygenerowany `STM32H7A3RITX_FLASH.ld`).
2. Tamże: **odznaczyć** *Discard unused sections (-Wl,--gc-sections)* – inaczej linker wyrzuci `Init`, `Write`, `StorageInfo`…
3. *Build Steps → Post-build*:
   `cmd.exe /C copy /Y "${BuildArtifactFileBaseName}.elf" "..\W25Q128_MustangRadio_H7A3.stldr"`
4. Optymalizacja: jak w przykładzie (`-Os` / `-O2`), bez znaczenia dla działania.

## 6. Zawartość QSPI (obrazy Si468x + licencja)

### 6.1 Mapa QSPI (propozycja – do akceptacji)

| Obszar | Adres | Rozmiar | Kto zapisuje |
|---|---|---|---|
| **Firmware Si468x**: tablica + obrazy | `0x90000000` – `0x903FFFFF` | 4 MB (zajęte ok. 1,6 MB, zapas na inne tunery) | loader – przy wgrywaniu firmware (Release `.elf`) lub osobno `.bin` |
| **Licencja** | `0x90400000` – `0x9040FFFF` | 1 blok 64 KB (wykorzystane kilkaset bajtów) | patrz pkt 7 (programator albo samo radio) |
| Wolne | `0x90410000` – `0x90FFFFFF` | ok. 11,9 MB | na przyszłość |

Zasady, żeby wgranie firmware nie skasowało licencji / innych danych:
1. **Obszary rozłączne i wyrównane do 64 KB** – loader kasuje blokami 64 KB (`W25Q_SECTOR_SIZE` w `Dev_Inf.c`); wspólny blok = skasowany początek sąsiada.
2. **Region w linkerze z ograniczoną długością:** `QSPI_FW (r) : ORIGIN = 0x90000000, LENGTH = 4M` – przekroczenie = błąd linkera, a nie nadpisana licencja.
3. **Nigdy pełne kasowanie:** bez `-e all` / *Full chip erase* w CubeProgrammer; w konfiguracji debugowania CubeIDE nie zaznaczać pełnego kasowania przed wgraniem (domyślnie wyłączone – sprawdzić). Pełne kasowanie (test loadera, krok 3 pkt 5) tylko na płytce bez licencji.

### 6.2 Tablica obrazów pod `0x90000000`

Aplikacja **nie korzysta z symboli linkera** (np. `_binary_..._start`) – czyta tylko tablicę pod stałym adresem. Dzięki temu ten sam kod działa w Debug (obrazy wgrane wcześniej osobno) i w Release (obrazy w `.elf`). Propozycja formatu (do ustalenia przy kroku 5):

| Pole | Opis |
|---|---|
| `magic` | np. `'S','I','6','8'` – pusty / skasowany QSPI = `0xFFFFFFFF` → log + menu bez tunera |
| `formatVersion` | wersja formatu tablicy |
| `fwRevision` | np. `"rev026"` (tekst do logu / menu informacyjnego) |
| `count` | liczba obrazów |
| wpisy `[count]` | `id` (ROM_PATCH / FMHD / DAB / AMHD / …), `offset` (od `0x90000000`), `size`, `crc32` |
| `crc32` tablicy | ochrona samej tablicy |

- Obrazy wyrównane co najmniej do 4 B (wygodnie do 4 KB); kolejność np. patch, FMHD, DAB, AMHD.
- CRC32 można liczyć sprzętowo (peryferium CRC w H7A3) – sprawdzane przed ładowaniem obrazu do Si468x.
- Pliki źródłowe (rev 026): `ROM_Patch/rom00_patch.016.bin` (5 796 B), `ROM_Patch/rom00_patch_mini.bin` (940 B), `FMHD/fmhd_radio_5_0_4.bin` (530 180 B), `DAB/dab_radio_5_0_5.bin` (521 448 B), `AMHD/amhd_radio_2_0_11.bif` (529 788 B). Który patch jest potrzebny – do sprawdzenia w `Firmware_Release_Notes` (wątek tunera).

### 6.3 Budowanie: jeden plik do ostatecznego wgrania, szybki debug

1. **Skrypt** (Python, np. `02_Firmware/04_si468x/make_qspi_image.py`) składa tablicę + obrazy w jeden `qspi_si468x_rev026.bin` – zapis do katalogu **bez spacji w ścieżce** (np. `02_Firmware/04_si468x/qspi/`), bo `rev 026` ma spację.
2. **`Radio_main/Core/Src/qspi_si468x.S`** – wkleja ten plik do osobnej sekcji:
   ```asm
   .section .qspi_si468x, "a"
   .balign 4
   .incbin "<ścieżka>/qspi_si468x_rev026.bin"
   ```
   **Kompilowany tylko w Release** (w Debug: *Properties → Exclude resource from build*).
3. **`STM32H7A3RITX_FLASH.ld`** (oba: Debug i Release):
   ```
   MEMORY:   QSPI_FW (r) : ORIGIN = 0x90000000, LENGTH = 4M
   SECTIONS: .qspi_si468x : { KEEP(*(.qspi_si468x)) } >QSPI_FW
   ```
   (Bez `NOLOAD` – sekcja ma być wgrywana przez loader. W Debug sekcja jest pusta → nic nie trafia do QSPI.)
4. **Ostateczne wgrywanie (Release):**
   `STM32_Programmer_CLI -c port=SWD mode=UR -el W25Q128_MustangRadio_H7A3.stldr -w Radio_main.elf -v -rst`
   → program do wewnętrznego flasha, obrazy do QSPI, licencja nietknięta. Opcjonalnie post-build `arm-none-eabi-objcopy -O ihex` → jeden `.hex` z obiema częściami (do wgrania wymaga loadera).
5. **Debug:** obrazy wgrane raz osobno: `-el ... -w qspi_si468x_rev026.bin 0x90000000 -v`; potem debug jak dziś (Debug `.elf` bez sekcji QSPI – bez kasowania i zapisu 1,6 MB przy każdym starcie). Ponownie tylko przy nowej wersji obrazów.

### 6.4 Pułapki przy wklejaniu obrazów do `.elf`
- **Nie generować `.bin` z `Radio_main.elf`** (`objcopy -O binary`): `.elf` obejmuje adresy od `0x08000000` do `0x90xxxxxx`, a `.bin` nie ma adresów – objcopy wypełni całą przerwę i powstanie plik ok. 2 GB. Do wgrywania tylko `.elf` albo `.hex` (`objcopy -O ihex`) – zawierają adresy.
- **CubeIDE nie śledzi zależności od pliku z `.incbin`:** po podmianie `qspi_si468x_rev026.bin` trzeba zrobić *Clean* albo wymusić przebudowanie `qspi_si468x.S` – inaczej w `.elf` zostaną stare obrazy. Kontrola: `fwRevision` z tablicy w logu po starcie.
- Inne sposoby wklejenia (rozważone 2026-12-16, odrzucone na rzecz `.incbin`): `objcopy -I binary` w pre-buildzie (symbole `_binary_<ścieżka>_start/_end/_size`, nazwy zależne od ścieżki, ręczny krok pre-build) oraz `TARGET(binary)` + `INPUT(...)` w skrypcie linkera (kapryśne – spacje w ścieżkach, kolejność `TARGET` / `OUTPUT_FORMAT`; ten sam skrypt dla Debug i Release, więc trudno wyłączyć obrazy w Debug).

### 6.5 Wariant: obrazy jako tablice C
- **Gotowe tablice są w repo:** `rev 026/DAB/dab_radio_5_0_5.h`, `FMHD/fmhd_radio_5_0_4.h`, `AMHD/amhd_radio_2_0_11.h` (`static const byte nazwa[] = {...}` – format z bibliotek Arduino, typ `byte`), `ROM_Patch/rom00_patch.016.h`, `ROM_Patch/rom00_patch_mini.c` (Segger Bin2C, `static const unsigned char _acrom00_patch_mini[940UL + 1]` – **o 1 bajt dłuższa** niż plik `.bin`; rozmiar brać z `.bin`, nie z `sizeof`).
- Żeby trafiły do QSPI, w jednym pliku `.c` / `.cpp`: `__attribute__((section(".qspi_si468x"), used))` przy definicji, `typedef uint8_t byte;` przed `#include`; `static` w nagłówkach → dołączać **tylko w jednym** pliku (inaczej kopia na każdy plik).
- Zalety: nie trzeba skryptu ani `.S`; tablicę obrazów (pkt 6.2) można zbudować w C (`sizeof`, adresy tablic) zamiast w skrypcie.
- Wady: źródła po ok. 3,3 MB na obraz – wolna kompilacja i ciężki indeksator CubeIDE; CRC trzeba policzyć osobno (skrypt albo przy pierwszym uruchomieniu); **aplikacja odwołuje się do symboli tablic** → nie da się ich wyłączyć w Debug bez `#if` (inaczej błędy linkera), a gdy są w Debug, każdy start debugowania przepisuje ok. 1,6 MB QSPI. Dla Debug musiałby zostać odczyt przez stałą tablicę pod `0x90000000` (jak w pkt 6.2) – czyli i tak dwa sposoby dostępu.
- **DECYZJA (użytkownik 2026-12-16): zostają pliki `.bin`** – `.incbin` + skrypt (pkt 6.3); tablic C nie używamy (najwyżej jako źródło do porównania przy teście CRC). Adresów obrazów nie ustawiamy atrybutami ani osobnymi sekcjami w linkerze (GCC nie ma atrybutu z adresem – tylko sekcja + adres w skrypcie linkera) – adresy ustala skrypt, aplikacja czyta je z tablicy pod `0x90000000`.

### 6.6 Stałe dane kodeków audio w QSPI (użytkownik 2026-12-31) – DO ZROBIENIA
**Kiedy (użytkownik 2026-12-31):** obsługę QSPI robimy na samym początku prac z Si4689; przeniesienie stałych danych dopiero, gdy QSPI działa.

**Zadanie:** przejrzeć stałe dane kodeków odtwarzacza plików i przenieść je z wewnętrznego flasha do QSPI, obok obrazów Si468x.

Stan 2026-12-31: program Debug zajmuje 1237 KB z 2048 KB (wolne 811 KB), Release 1133 KB (wolne 915 KB). Miejsca dziś nie brakuje.

| Kodek (plik `.o` w `device_audioFilesPlayer_codecs/`) | Stałe dane | Uwagi |
|---|---|---|
| MIDI (`midiLibrary`) | 440 KB (bajtów 440 273) | w tym `eas_samples` 424 354 B: jedna tablica z brzmieniami, **od niej zacząć** |
| OGG (`oggLibrary`) | 52 KB | okna `vwin*`, `crc_lookup` |
| Opus (`opusLibrary`) | 32 KB | |
| AAC (`aacLibrary`) | 31 KB | |
| WMA (`wmaLibrary`) | 26 KB | |
| Speex | 12 KB | |
| Musepack | 12 KB | dwa pliki `.o` |
| MP3, WAV, FLAC | po 7–8 KB | |

Propozycja (nic jeszcze nie sprawdzone na sprzęcie):
1. **Najpierw tylko `eas_samples`** – to ok. 70 % stałych danych kodeków. Reszta to małe tabele czytane przy każdej ramce; w QSPI mogą spowolnić dekodery, a dają razem ok. 180 KB. Przenosić tylko, gdy zabraknie miejsca.
2. **Bez zmian w bibliotece:** w skrypcie linkera osobna sekcja na `*(.rodata.eas_samples)`, przed ogólnym `*(.rodata*)`; sprawdzić, że kompilator daje tablicy własną sekcję (`-fdata-sections`).
3. **Osobny obszar w mapie 6.1**, wyrównany do 64 KB, rozłączny z obrazami Si468x i licencją.
4. **QSPI w trybie memory-mapped przed graniem;** gdy pusty lub nie działa, MIDI pomijane z logiem, reszta kodeków gra. Tu kod korzysta z symbolu linkera, więc dane muszą pasować do wersji programu (inaczej niż obrazy z tablicą 6.2).
5. **Pomiar przed decyzją:** obciążenie MIDI (dziś ok. 35–47 %) z brzmieniami w QSPI, bez cache i z D-Cache, przy 64 głosach. QSPI jest wolniejsze od wewnętrznego flasha, a próbki są czytane w wielu miejscach naraz.

**Obowiązkowe testy odtwarzania po przeniesieniu (użytkownik 2026-12-31):** QSPI jest wolniejsze niż wewnętrzny flash, więc trzeba sprawdzić na radiu, czy muzyka gra płynnie. Dotyczy każdego kodeka, którego dane przeniesiono (wyjątek od zasady „działających formatów nie sprawdzać ponownie”), plus jeden plik kontrolny z kodeka nieprzeniesionego.
- **Przed zmianą** zmierzyć te same pliki na tej samej wersji programu, żeby było z czym porównać.
- **Płynność:** 0 braków w zwykłym graniu, obciążenie i najdłuższa ramka (`radio.py`). MIDI: `venture.mid`, `bach_prelude1.mid`, `bach.rmi` i plik z wieloma głosami naraz.
- **Dźwięk:** bufor I2S zgodny ze wzorcem z PC (`pcmcor.py`), ton 1000 Hz mikrofonem tam, gdzie jest taki plik, ocena słuchem.
- **Obsługa:** FF, FR, pauza, poprzedni, następny (`ops.py`), koniec pliku (`koniec2.py`), powrót z innego źródła (`wznow.py`).
- **Razem z tunerem:** granie zaraz po ładowaniu obrazu Si468x z QSPI i po przełączaniu źródeł.
- **QSPI puste lub niedziałające:** MIDI pominięte z logiem, reszta gra, radio się nie zawiesza.
- **Gdy pojawią się braki albo obciążenie wyraźnie wzrośnie:** włączyć cache i zmierzyć ponownie; jeśli nie pomoże, dane tego kodeka wracają do wewnętrznego flasha.
- Skrypty: `D:\MustangRadio_narzedzia_testowe_2026-12-30`; pliki testowe: karta (`Formaty`, `Testy2`, `Testy3`).

## 7. Klucz licencji

- **Nie przechowywać klucza, który da się po prostu skopiować:** W25Q128 to osobny układ z jawną zawartością (programator z klipsem SOIC); **H7A3 nie ma OTFDEC** (sprzętowe deszyfrowanie QSPI – tylko H7B0/H7B3); RDP chroni tylko wnętrze STM32.
- **Propozycja: klucz przywiązany do egzemplarza procesora** – podpis (np. Ed25519 / ECDSA) unikalnego numeru STM32 (96 bitów, `UID_BASE` = `0x08FFF800`) zrobiony kluczem prywatnym trzymanym na PC; w firmware tylko klucz publiczny + weryfikacja. Skopiowany klucz nie działa na innym radiu, nowego nie da się wygenerować bez klucza prywatnego → miejsce przechowywania przestaje mieć znaczenie dla bezpieczeństwa.
- **Gdzie zapisać – DO DECYZJI (zależy, jak klucz trafia do radia):**
  - **OTP w STM32** (1 KB, `FLASH_OTP_BASE` = `0x08FFF000`) – zapis jednorazowy i nieusuwalny, wewnątrz procesora; gdy klucz wgrywany raz przy produkcji programatorem. Pomyłki nie da się cofnąć – test ostrożnie.
  - **Blok licencji w QSPI** (`0x90400000`, pkt 6.1) – gdy klucz ma się dać zmienić / wgrać później (np. aktywacja przez radio / ESP32). Zapis przez `Radio_main` w czasie pracy wymaga: kasowania sektora 4 KB i zapisu stron 256 B (`W25Q128.c`), **wyłączenia memory-mapped na czas zapisu** (mutex – nikt nie czyta wtedy `0x90…`, także obrazów Si468x), ochrony przed zanikiem zasilania (dwie kopie z CRC).
- **RDP Level 1 w wersji produkcyjnej** – blokuje zgranie / zmianę firmware (i sprawdzania licencji) przez SWD; zdjęcie RDP kasuje wewnętrzny flash. Do debugowania Level 0.
- Pełnej ochrony przed zdeterminowanym atakiem to nie daje, ale kopiowanie klucza i grzebanie w firmware przez SWD przestają działać.

## 8. Plan kroków (każdy kończy się testem)

### Krok 1 – nowy projekt loadera + CubeMX (użytkownik w CubeIDE, wg pkt 3)
- **Test:** projekt się kompiluje (pusty `main`); w wygenerowanym `octospi.c` sprawdzić piny i AF z tabeli pkt 2 oraz `PWR_LDO_SUPPLY` w `main.c`.

### Krok 2 – przeniesienie plików loadera (Claude, diff do akceptacji)
- Kopia plików z pkt 4, zmiana nazwy w `Dev_Inf.c`, ustawienia z pkt 5.
- **Test:** powstaje `.stldr`; `arm-none-eabi-objdump -h W25Q128_MustangRadio_H7A3.stldr` → sekcje kodu od `0x24000004`, osobny segment z `.Dev_info`; `arm-none-eabi-nm` → widoczne `Init`, `Write`, `SectorErase`, `MassErase`, `Verify`, `CheckSum`, `StorageInfo`.

### Krok 3 – test loadera w STM32CubeProgrammer (sprzęt)
- Przygotowanie: `.stldr` → `C:\Program Files\STMicroelectronics\STM32Cube\STM32CubeProgrammer\bin\ExternalLoader\` (CubeIDE ma własną kopię CubeProgrammera w `plugins\...cubeprogrammer...\tools\bin\ExternalLoader\` – tam też skopiować, jeśli loader ma być widoczny w debuggerze).
- Połączenie: `mode=UR` (under reset), żeby `Radio_main` nie przeszkadzał.
- **Lista testu (GUI, zakładka *EL* → zaznaczyć loader → Connect):**
  1. Odczyt `0x90000000`, 0x100 B (czysty układ: `0xFF`).
  2. Kasowanie jednego sektora (0).
  3. Zapis małego `.bin` pod `0x90000000` + weryfikacja.
  4. Zapis pliku > 64 KB (przez granicę bloku) + weryfikacja.
  5. Full chip erase (trwa do ~40–200 s) → odczyt `0xFF` (tylko teraz – później nigdy, pkt 6.1).
  6. **Zachowanie sąsiednich bloków:** zapis wzorca pod `0x90400000`, potem zapis innego pliku pod `0x90000000` → wzorzec pod `0x90400000` nietknięty.
  7. To samo z CLI:
     `STM32_Programmer_CLI -c port=SWD mode=UR -el "<ścieżka>\W25Q128_MustangRadio_H7A3.stldr" -w test.bin 0x90000000 -v`
     `STM32_Programmer_CLI -c port=SWD mode=UR -el "<...>.stldr" -r32 0x90000000 0x100`
- Jeśli nie działa: najpierw odczyt JEDEC ID (W25Q128JV: `EF 40 18`) – debug loadera przez `main()` testowy jak w przykładzie (`main.c` przykładu, `USER CODE BEGIN 2`), uruchamiany jako zwykła aplikacja.

### Krok 4 – podpięcie loadera do debugowania `Radio_main` (bez zmian w kodzie)
- `Radio_main Debug.launch` → *Debugger* → *External loaders* → *Add* → `.stldr`; sprawdzić, że pełne kasowanie jest wyłączone.
- **Test:** debug startuje jak dotąd (Debug `.elf` nie ma sekcji pod `0x90000000`); w konsoli widać ładowanie loadera.

### Krok 5 – obraz QSPI z plików Si468x rev 026
- Ustalenie formatu tablicy (pkt 6.2) i skrypt `make_qspi_image.py` (pkt 6.3 p. 1).
- **Test:** skrypt składa `qspi_si468x_rev026.bin`; wgranie `-w ... 0x90000000 -v`; odczyt tablicy `-r32 0x90000000 0x40` zgodny z wydrukiem skryptu.

### Krok 6 – QSPI w `Radio_main` (odczyt)
- `Radio_main.ioc`: OCTOSPI1 jak w pkt 3.4, ale **ClockPrescaler = 3** (OCTOSPI z HCLK 280 MHz → ≈ 93 MHz).
- Sterownik `W25Q128.c` do `Radio_main` (C++ – `extern "C"`), przy starcie: init + `W25Q128_OSPI_EnableMemoryMappedMode()`.
- Odczyt i sprawdzenie tablicy (magic, CRC tablicy i obrazów), log: rewizja, lista obrazów, wynik CRC. Brak / błąd tablicy → log, radio działa dalej bez tunera.
- **Test:** log z poprawną tablicą; wstrzyknięcie błędu (RAM injection / skasowany blok) → log błędu, brak awarii.

### Krok 7 – Release: obrazy w `.elf`, wgrywanie jednym poleceniem
- `qspi_si468x.S` (tylko Release) + region `QSPI_FW` w linkerze (pkt 6.3 p. 2–4).
- **Test:** `arm-none-eabi-objdump -h Release/Radio_main.elf` → sekcja `.qspi_si468x` pod `0x90000000`; Debug `.elf` bez niej; wgranie Release jednym poleceniem + weryfikacja; blok licencji (`0x90400000`) nietknięty.

### Krok 8 – licencja (po decyzji z pkt 7)
- Format klucza, narzędzie na PC do podpisywania UID, weryfikacja w `Radio_main`, zapis (OTP albo blok QSPI), RDP w produkcji.

### Później – ładowanie obrazów do Si468x
- Wątek tunera (`Kontekst_FM_AM_DAB_firmware.md`): `HOST_LOAD` porcjami prosto spod `0x90…`, oddawanie mutexu szyny I2C. Czas ładowania wyznacza I2C (100 kHz ≈ 48 s; 400 kHz ≈ 12 s; alternatywy: SPI do Si468x albo `FLASH_LOAD` z własnej flash modułu – breakout `05a sst25vf016b`, nieprzeglądany).
- Gdyby w QSPI kiedyś miał być kod: tylko pułapki sprzętowe (8 w M7); nie wołać przed włączeniem memory-mapped (startup, konstruktory globalne, wczesne przerwania); podczas zapisu QSPI memory-mapped wyłączony.

## 9. Użycie loadera (po krokach 1–4)

| Gdzie | Jak |
|---|---|
| CubeProgrammer GUI | zakładka *EL* → loader; potem odczyt pod `0x90000000`, *Erasing & Programming* (`.bin` z adresem, `.hex` / `.elf` z adresami w pliku), kasowanie wybranych sektorów (**nie** *Full chip erase* – licencja) |
| CubeProgrammer CLI | do zwykłego polecenia dodać `-el <loader>.stldr`; Release `.elf` wgrywa naraz wewnętrzny flash i obrazy: `-el ... -w Radio_main.elf -v -rst` |
| Debug CubeIDE | *Debugger → External loaders* (krok 4) |
| OpenOCD | **nie** używa `.stldr` (ma własny `stmqspi`, wymagałby osobnej konfiguracji pinów) – do halt STM32 bez zmian |

Uwagi:
- Podgląd `0x90000000` w debuggerze `Radio_main` działa dopiero po włączeniu memory-mapped przez aplikację.
- Gdy `Radio_main` już używa OCTOSPI – łączyć się `mode=UR`, żeby aplikacja nie mieszała w kontrolerze w trakcie pracy loadera.

## 10. Decyzje otwarte
- [ ] Lokalizacja projektu loadera (propozycja: `02_Firmware/02_STM32/W25Q128_ExternalLoader/`).
- [ ] Nazwa loadera (propozycja: `W25Q128_MustangRadio_H7A3`).
- [ ] Czy `.stldr` trzymać w gicie (propozycja: tak, obok projektu).
- [ ] Mapa QSPI (pkt 6.1) i format tablicy obrazów (pkt 6.2).
- [ ] Który ROM patch Si468x (`rom00_patch.016` czy `_mini`) – wątek tunera.
- [ ] Licencja: jak klucz trafia do radia → OTP czy blok QSPI; algorytm podpisu (pkt 7).
- [ ] Poprawka zapisu rejestrów statusu (pkt 4.1) – po kroku 3.
