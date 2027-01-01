# KONTEKST: Mustang Radio – procesor audio (TDA7419 / TDA7418 / następcy) – wymienne układy

> **Dla Claude:** przeczytaj ten plik ORAZ `KONTEKST_I2C.md` (zasady pracy – sekcja 0, środowisko i testy – sekcja 1, łącze STM32 ↔ ESP32). Zasady pracy z głównego pliku obowiązują także tutaj.
> Utworzony 2026-12-07 na prośbę użytkownika. Wątek NIE jest jeszcze rozpoczęty – plik zbiera stan, wymagania i pomysł architektury.
> Powiązane: `Kontekst_FM_AM_DAB_firmware.md` (tunery – ten sam pomysł wymiennych układów), `KONTEKST_NVS_ZAPISYWANIE_USTAWIEN.md` (zapis ustawień audio).

---

## 1. STAN (2026-12-07)

### 1.1 Głośność (VOL) – tylko `assert`
- STM32 `radioMenu::menuFunction_volIncrement()` / `menuFunction_volDecrement()` (`Core/Src/SileliS_code/menu_radioMenu.cpp`) – log `Dorobic zwiekszenie / zmniejszenie glosnosci` (od 2027-01-01 bez `assert(0)`: gałka VOL nie zatrzymuje już menu).
- Skutek: **każdy obrót enkodera VOL zatrzymuje task menu STM32** (reszta STM32 działa, łącze z ESP32 wraca, ale menu nie reaguje – np. brak ReturnInit po powrocie łącza). Zauważone w teście S4b3a 2026-12-07; naprawa: reset STM32.
- **Decyzja użytkownika 2026-12-07: asserty zostają do napisania sterownika procesora audio** – zostaną zastąpione wywołaniem warstwy audio (pkt 3).
- Przy testach innych wątków: nie kręcić VOL (albo liczyć się z resetem STM32).

### 1.2 Peryferia audio w menu – dziś tylko diody / wskazówka
- Menu peryferiów STM32 (`menu_radioMenu_periphery_*`: treble, middle, bass, subwoofer, lhBoost, leftRight, frontRear, …) ustawia tylko stan w ESP32 (diody, silnik wskazówki, klawisze – `..._Init` / `..._ReturnInit` od M1); **nie steruje żadnym układem audio**. Docelowo każde peryferium = parametr procesora audio (wywołanie warstwy audio).

---

### 1.3 Płytka TDA7419 – poprawki schematu (2027-01-01, robi użytkownik w KiCad, przed uruchomieniem układu)
- **Nóżka 27 (VREF) jest połączona z GNDA, a według noty ST to wyjście** → odłączyć; propozycja 10 µF / 25 V X7R do GNDA. Porównać z rys. 24 na str. 28 noty (rysunku nie udało się odczytać).
- **C5 (10 µF, zasilanie 9 V) ma plus na masie** → odwrócić albo dać ceramik X7R 25 V; sprawdzić też na zmontowanej płytce.
- **C14, C15:** 22 nF → 1 µF X7R (przy 22 nF i 50 kΩ basy obcięte poniżej ok. 145 Hz w trybie AC). C6, C8, C11, C13: 0 Ω, bo wzmacniacz ma kondensatory na wejściach. C4 (CREF) zostaje elektrolitem.
- **Stan TDA7419 nieznany:** radio gra z gniazda jack modułu GY-PCM5102, z pominięciem TDA7419. Zasilać przez U5 (AP2204K-ADJ, wejście do 24 V, ok. 9,0 V z +12 V; JP1 w pozycji 2-3), dodać 1 µF / 50 V na wejściu U5. Przez Q1 (JP1 1-2) nie ma ograniczenia prądu.
- **Linia 9 V w zasilaczu była na zwarciu** (przyczyna nieznaleziona): mierzyć osobno zasilacz i płytkę TDA7419; podejrzane D5 (PDZ10B, mała moc), C5 na płytce TDA7419, Q1, przetwornica B2. Do tego czasu nie podłączać +9 V do płytki TDA7419.
- **D6 na +5 V (zasilacz final):** SD05T1G zamiast Zenera 5,1 V; lepiej dopasowana 1SMB5919BT3G (5,6 V, 3 W, SMB). Najsłabsze na 5 V są WS2812B (maks. 5,3 V) → ustawić 5,0 V; zalecany bezpiecznik przed każdą przetwornicą.
- **Przełącznik I2S** (bramki albo 2 × SN74HCS153DR) i złącza I2S z GND: `KONTEKST_MP3.md` sekcja 2.
- **Następcy:** DSP programowane (ADAU1452 / 1701) odrzucone przez użytkownika. ROHM BU32107EFV-M (nota w katalogu `02 TDA741x preamp`): wejścia I2S, korektor i DAC w jednym, sterowanie I2C bez programu; przeszkody: nóżki co 0,65 mm (użytkownik lutuje ręcznie, TSSOP odpada), brak 11,025 / 12 / 22,05 kHz, dostępność niepotwierdzona.

---

## 2. WYMAGANIE (użytkownik 2026-12-07): wymienne układy – TDA7419 jest OBSOLETE

- **TDA7419 – obsolete** (wycofany). Także **TDA7418 – obsolete**. Firmware ma pozwolić obsłużyć TDA7419, TDA7418 i **inne, nowsze** procesory audio – wybór przy kompilacji.
- Pomysł użytkownika: **`#define` w pliku konfiguracyjnym `radio_audio_peryferia_setup.h`** (np. `AUDIO_PROCESSOR_TDA7419` / `AUDIO_PROCESSOR_TDA7418` / …) – plik do utworzenia przy starcie wątku; ten sam plik wybiera tuner (`Kontekst_FM_AM_DAB_firmware.md`).
- Różnice między układami (zakresy, kroki, liczba kanałów / wyjść, obecność subwoofera, loudness, filtry, wejścia, adresy I2C) – **do sprawdzenia w kartach katalogowych** przy projektowaniu (nie z pamięci).

---

## 3. POMYSŁ ARCHITEKTURY (propozycja do uzgodnienia – nic nie jest jeszcze ustalone; sposób wyboru układu – pkt 4.2)

### 3.1 Warstwa abstrakcji + wybór przy kompilacji
- **Interfejs procesora audio** (klasa bazowa / zestaw metod), np.: `setVolume()`, `setBass()`, `setMiddle()`, `setTreble()`, `setSubwoofer()`, `setLoudness()` (lhBoost), `setBalanceLeftRight()`, `setFaderFrontRear()`, `selectInput(source)`, `mute()`, `init()`, `getCapabilities()`.
- **Implementacje** – osobne pliki na układ: `audio_tda7419.cpp/.h`, `audio_tda7418.cpp/.h`, kolejne (nowsze układy) – każda tłumaczy wspólne wartości (np. dB / procenty) na rejestry swojego układu.
- **`radio_audio_peryferia_setup.h`**: `#define` wybierający implementację (dokładnie jedna) + `#error`, gdy żadna / kilka wybrane; tworzenie obiektu w jednym miejscu (`initTaskFunctions()`, wzorzec `static` + wskaźnik, jak inne urządzenia).

### 3.2 Menu dopasowane do możliwości układu (capabilities)
- Peryferia, których dany procesor nie ma (np. brak subwoofera / loudness) – węzeł menu nie powstaje albo jest pomijany (`createDeviceMenuList_periphery()` na podstawie `getCapabilities()` / `#define`).
- Zakresy / kroki wskazówki i diod (ESP32) – z możliwości układu (np. zakres basów w dB → pozycja wskazówki).

### 3.3 I2C i obsługa błędów
- Procesor audio = nowy `case` adresu w `i2cMaster::i2cErrorHandler()` (`KONTEKST_I2C.md`, sekcja 3) – adres z implementacji układu.
- Wspólna szyna I2C STM32 z ESP32 i tunerem – blokada szyny (`i2cMasterMutexTake/Give`).

### 3.4 Kolejność kroków (propozycja)
1. Ustalenia: lista obsługiwanych procesorów; plik `radio_audio_peryferia_setup.h`; interfejs procesora audio.
2. Sterownik TDA7419 (jest na płytce) za interfejsem → `menuFunction_volIncrement/Decrement` (zamiast `assert`) i peryferia audio → test.
3. Zapis ustawień audio (wątek NVS).
4. Kolejne implementacje (TDA7418, nowsze procesory) – po wybraniu konkretnych układów.

---

- **Nieudany Init → led3 czerwona, zostajemy w menu:** wspólna zasada, `KONTEKST_I2C.md` sekcja 0 pkt 20. Dotyczy AUX i peryferiów korektora (np. procesor audio nie odpowiada na I2C).

## 4. DO USTALENIA przy starcie wątku
1. Jakie konkretne nowsze procesory audio wchodzą w grę (karty katalogowe, dostępność).
2. **SPOSÓB WYBORU UKŁADU – DO POSTANOWIENIA (użytkownik 2026-12-07)** – trzy warianty (można łączyć):
   - **(a) klasy + dziedziczenie, metody wirtualne** – wspólna klasa bazowa (interfejs), układ = klasa pochodna; menu woła metody przez wskaźnik na bazę. Plus: jeden kod menu dla wszystkich układów, łatwo dodać nowy układ. Minus: narzut wywołań wirtualnych (pomijalny), wszystkie sterowniki w binarce, jeśli wybór w czasie pracy.
   - **(b) `#define` w `radio_audio_peryferia_setup.h` (wybór przy kompilacji)** – kompilowany tylko wybrany sterownik (`#if` / osobne pliki). Plus: najmniejszy kod, błędy wychodzą przy kompilacji (`#error` przy braku / kilku). Minus: inny sprzęt = inna kompilacja.
   - **(c) wykrywanie przy starcie – STM32 pinguje adresy I2C** i sam ustala, jakie układy są na płytce (ewentualnie dodatkowo odczyt rejestru ID, gdzie jest). Plus: jedna binarka dla różnych wersji płytki. Minus: wymaga (a) – wszystkie sterowniki w binarce; układy na tym samym adresie trzeba rozróżnić rejestrem ID; brak odpowiedzi = brak układu czy awaria (decyzja: menu bez tej funkcji + log).
   - Możliwe połączenia: (a)+(b) – interfejs wirtualny, a `#define` wybiera, która klasa pochodna jest kompilowana / tworzona; (a)+(c) – interfejs wirtualny, obiekt tworzony po wykryciu pingiem.
3. Jednostki wspólnego interfejsu (dB, kroki, procenty) i mapowanie na wskazówkę / diody ESP32.
4. Gdzie trzymać `radio_audio_peryferia_setup.h` (STM32 `Core/Inc/` – tylko STM32 steruje audio i tunerem).
