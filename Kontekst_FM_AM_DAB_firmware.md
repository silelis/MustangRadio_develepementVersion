# KONTEKST: Mustang Radio – tunery FM / AM / DAB – FIRMWARE (Si468x / TEA5767 / inne – wymienne układy)

> **Dla Claude:** przeczytaj ten plik ORAZ `KONTEKST_I2C.md` (zasady pracy – sekcja 0, środowisko i testy – sekcja 1, łącze STM32 ↔ ESP32). Zasady pracy z głównego pliku obowiązują także tutaj.
> Utworzony 2026-12-07 na prośbę użytkownika (wydzielony z kontekstu audio). Wątek NIE jest jeszcze rozpoczęty – plik zbiera stan, wymagania i pomysł architektury.
> Powiązane: `KONTEKST_SI468X_POPRAWKI_HW.md` (SPRZĘT modułu Si4689 – schematy KiCad), `KONTEKST_AUDIO_TDA7419.md` (procesor audio – ten sam pomysł wymiennych układów i wspólny plik `radio_audio_peryferia_setup.h`), stary sterownik Si468x (projekt testowy): `02_Firmware/02_STM32/testowe/old/STM32_HAL_si468x-driver-main/Core/Src/Silelis_code/` (`si468xCore`, `si468xFM`, `si468xDAB`, `si468xAM`, `si468x_defines.h`, `RDSDecoder`, `SileliSMemDynamicAlocator`).

---

## 1. STAN (2026-12-07)
- Menu audio STM32 ma węzły **FM, DAB+, AM** (`menu_radioMenu_audio_fm/dab/am.cpp/.h`) – szkielety (logi `Init` / `ReturnInit` / `DestroyInit`), **bez sterownika tunera**.
- Sprzęt: moduł **Si4689** (DAB/FM/AM) – przegląd schematów w `KONTEKST_SI468X_POPRAWKI_HW.md`.
- **PRZYPOMNIEĆ UŻYTKOWNIKOWI, GDY Si4689 NIE GRA: sprawdzić, czy jego I2S jest fizycznie podłączone** (CLK / WS / SDO modułu Si468x → złącze I2S1 płytki TDA741x, rezystory szeregowe R7–R9 → DAC PCM5102; tor wspólny ze STM32 i ESP32 – `KONTEKST_MP3.md` sekcja 2).
- **Parametry I2S na wspólnej szynie → DAC PCM5102 (użytkownik 2026-12-27) – Si4689 ustawić tak samo jak STM32** (ustawienia I2S1 STM32: `Radio_main.ioc`, `Core/Src/i2s.c`; na STM32 sprawdzone na sprzęcie 2026-12-27 sinusem 1000 / 500 Hz):
  - master (Si4689 sam nadaje BCK i WS), tylko nadawanie, bez MCLK;
  - standard I2S Philips, stereo (L + R), 16 bitów danych w ramce 32-bitowej na kanał → BCK = 64 × fs = 3,072 MHz;
  - 48 kHz, polaryzacja zegara Low.
  - Właściwości Si468x (nazwy i adresy ze starego sterownika `testowe/old/STM32_HAL_si468x-driver-main`): `PROP_DIGITAL_IO_OUTPUT_SELECT` 0x0200 = 0x8000 (master), `PROP_DIGITAL_IO_OUTPUT_SAMPLE_RATE` 0x0201 = 48000 (0xBB80), `PROP_DIGITAL_IO_OUTPUT_FORMAT` 0x0202 – próbka 16 bitów, slot 32 bity, ramka I2S (wartość wyliczyć z AN649; w starym kodzie zakomentowane 0x1000 = tylko próbka 16 bitów).
  - **Do sprawdzenia w AN649 / karcie katalogowej:** format 0x0202, czy 48 kHz działa dla DAB, FM i AM, włączenie wyjścia I2S (pin config), stan pinów I2S po resecie i przy wyłączonym wyjściu.
  - Szyna wspólna: Si4689 nadaje dopiero, gdy ESP32 i STM32 mają piny I2S w high-Z; po wyjściu z FM / AM / DAB jego piny też muszą być w high-Z.
- Stary sterownik Si468x istnieje tylko w projekcie testowym (`testowe/old/...`) – do przeniesienia / przepisania za interfejsem tunera (pkt 3).
- Ładowanie obrazów Si4689 (~520 kB po I2C ~100 kHz → ~48 s) – uwaga w `KONTEKST_I2C.md` sekcja 5: `HOST_LOAD` porcjami, oddawanie mutexu szyny po porcji (szyna wspólna z ESP32 – łącze keep-alive nie może czekać ~48 s), rozważyć 400 kHz lub SPI flash.

---

- **led3 (dioda statusu) – AM / FM / DAB: „Active antena”, do zrobienia przy tym wątku** (przeniesione z zamkniętego kontekstu BT 2026-12-16): ciało `radioMenu<Urządzenie>_Led3Refresh()` jest puste – wzorzec jak w BT (`radioMenuAudioBluetooth_Led3Refresh`, `menu_radioMenu_audio_bluetooth.cpp`): funkcja liczy kolor ze stanu urządzenia, wiązana w `ReturnInit`.
  - **ZASADA:** task nadzoru anteny zapisuje tylko stan anteny i woła `parserFunction::led3RefreshToRadioMenu(enum FM / AM / DAB)`; kolor ustawia TYLKO `xxx_Led3Refresh()` aktywnego urządzenia (klawisz wirtualny, task menu). Pełny opis: `KONTEKST_MP3.md` 9.0 „Led3 – jak działa”.

## 2. WYMAGANIE (użytkownik 2026-12-07): wymienne tunery
- Tuner wybierany przy kompilacji: **Si4689** (DAB/FM/AM) albo inny z rodziny **Si468x** (x – inny wariant; różne pasma), albo np. **TEA5767 – tylko FM**; docelowo także inne układy.
- Pomysł użytkownika: **`#define` w `radio_audio_peryferia_setup.h`** (np. `TUNER_SI4689` / `TUNER_SI468x` / `TUNER_TEA5767`) – ten sam plik wybiera procesor audio (`KONTEKST_AUDIO_TDA7419.md`).
- Różnice między układami (pasma, RDS / DLS, interfejs I2C / SPI, obrazy firmware, adresy) – **do sprawdzenia w kartach katalogowych** (nie z pamięci).

---

## 3. POMYSŁ ARCHITEKTURY (propozycja do uzgodnienia – nic nie jest jeszcze ustalone; sposób wyboru układu – pkt 4.2)

### 3.1 Interfejs tunera + implementacje
- **Interfejs tunera**: `init()` (np. ładowanie obrazu Si468x), `setBand(FM/DAB/AM)`, `tune()`, `seek()`, `getRds()` / metadane DAB, `getSignalQuality()`, `getCapabilities()` (jakie pasma obsługuje).
- **Implementacje** – osobne pliki: `tuner_si468x.cpp/.h` (warianty Si468x – parametr / `#define`), `tuner_tea5767.cpp/.h` (tylko FM), kolejne.
- Wybór w `radio_audio_peryferia_setup.h` (dokładnie jeden tuner, `#error` przy braku / kilku); obiekt tworzony w `initTaskFunctions()` (wzorzec `static` + wskaźnik).

### 3.2 Menu dopasowane do możliwości tunera
- `createDeviceMenuList_audio()` buduje węzły FM / DAB+ / AM tylko dla pasm, które tuner obsługuje (`getCapabilities()` / `#define`): przy TEA5767 tylko FM; przy wariancie Si468x bez DAB – bez DAB+.
- Wskazówka (ESP32 – silnik) jako skala częstotliwości / listy stacji – mapowanie do ustalenia.

### 3.3 I2C i obsługa błędów
- **Si4689: sekwencyjny odczyt i zapis I2C** (duże struktury, odpowiedzi zmiennej długości). Metody pisać od razu jako wspólne w `i2cMaster`: po sprawdzeniu na Si4689 przerobić na nie wszystkie urządzenia na szynie, także ESP32 (użytkownik 2026-12-29). Opis, wzór i pułapki: `KONTEKST_I2C.md` sekcja 5.
- Tuner = nowy `case` adresu w `i2cMaster::i2cErrorHandler()` (`KONTEKST_I2C.md`, sekcja 3).
- Długie transfery (obrazy Si468x) porcjami, z oddawaniem mutexu szyny – nie blokować łącza z ESP32 (keep-alive co 1 s, DOWN po 5 s, power off po 30 s w Release).

- **Nieudany Init → led3 czerwona, zostajemy w menu:** wspólna zasada, `KONTEKST_I2C.md` sekcja 0 pkt 20. Dotyczy FM, AM, DAB+ (np. tuner nie odpowiada na I2C, brak pamięci); `Led3Refresh` tych urządzeń nie ustawia jeszcze żadnego koloru.

### 3.4 Kolejność kroków (propozycja)
0. **NA SAMYM POCZĄTKU prac z Si4689 (użytkownik 2026-12-31): obsługa QSPI** – loader i odczyt w `Radio_main` (`KONTEKST_LOADER_QSPI.md` pkt 8). Potem stałe dane kodeków do QSPI i testy płynności odtwarzania (tam pkt 6.6).
1. Ustalenia: lista obsługiwanych tunerów; interfejs tunera; wspólny `radio_audio_peryferia_setup.h` (z wątkiem audio).
2. Przeniesienie / przepisanie sterownika Si468x ze starego projektu za interfejsem; ładowanie obrazów porcjami.
3. FM → DAB → AM w menu (Init / ReturnInit / DestroyInit węzłów audio), test.
4. Kolejne implementacje (TEA5767 itd.) – po wybraniu konkretnych układów.

---

## 4. DO USTALENIA przy starcie wątku
1. Jakie konkretne tunery mają być obsługiwane (karty katalogowe, dostępność).
2. **SPOSÓB WYBORU UKŁADU – DO POSTANOWIENIA (użytkownik 2026-12-07)** – trzy warianty (można łączyć):
   - **(a) klasy + dziedziczenie, metody wirtualne** – wspólna klasa bazowa (interfejs), układ = klasa pochodna; menu woła metody przez wskaźnik na bazę. Plus: jeden kod menu dla wszystkich układów, łatwo dodać nowy układ. Minus: narzut wywołań wirtualnych (pomijalny), wszystkie sterowniki w binarce, jeśli wybór w czasie pracy.
   - **(b) `#define` w `radio_audio_peryferia_setup.h` (wybór przy kompilacji)** – kompilowany tylko wybrany sterownik (`#if` / osobne pliki). Plus: najmniejszy kod, błędy wychodzą przy kompilacji (`#error` przy braku / kilku). Minus: inny sprzęt = inna kompilacja.
   - **(c) wykrywanie przy starcie – STM32 pinguje adresy I2C** i sam ustala, jakie układy są na płytce (ewentualnie dodatkowo odczyt rejestru ID, gdzie jest). Plus: jedna binarka dla różnych wersji płytki. Minus: wymaga (a) – wszystkie sterowniki w binarce; układy na tym samym adresie trzeba rozróżnić rejestrem ID; brak odpowiedzi = brak układu czy awaria (decyzja: menu bez tej funkcji + log).
   - Możliwe połączenia: (a)+(b) – interfejs wirtualny, a `#define` wybiera, która klasa pochodna jest kompilowana / tworzona; (a)+(c) – interfejs wirtualny, obiekt tworzony po wykryciu pingiem.
3. Interfejs Si468x (I2C czy SPI) i sposób ładowania obrazów (z flash STM32 / z zewnętrznej SPI flash). **2026-12-16:** obrazy rev 026 planowane w QSPI STM32 (W25Q128, `0x90000000`, tablica z CRC) – `KONTEKST_LOADER_QSPI.md` pkt 6.
   - **DO ZROBIENIA (użytkownik 2026-12-31): przejrzeć stałe dane kodeków audio i przenieść je do QSPI**, bo będą tam też pliki `.bin` Si468x. Lista z rozmiarami i warunki: `KONTEKST_LOADER_QSPI.md` pkt 6.6.
4. Mapowanie częstotliwości / stacji na wskazówkę i diody ESP32.
