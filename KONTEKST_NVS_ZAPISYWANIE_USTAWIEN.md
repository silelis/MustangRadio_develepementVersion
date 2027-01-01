# KONTEKST: Mustang Radio – NVS / zapisywanie ustawień radia (w tym reset do ustawień fabrycznych)

> **Dla Claude:** przeczytaj ten plik ORAZ `KONTEKST_I2C.md` (zasady pracy – sekcja 0, środowisko i testy – sekcja 1, łącze STM32 ↔ ESP32 – sekcja 2). Zasady pracy z głównego pliku obowiązują także tutaj.
> Utworzony 2026-12-07 na prośbę użytkownika. Wątek NIE jest jeszcze rozpoczęty – plik zbiera stan i miejsca w kodzie, które czekają na ten wątek.

---

## 1. STAN (2026-12-07)

### 1.1 Reset do ustawień fabrycznych – NIE WDROŻONY (tylko `assert`)
- **STM32:** `radioMenu::menuFunction_resetToDefaultLongPress()` (`Core/Src/SileliS_code/menu_radioMenu.cpp`) – dziś tylko log `Dorobic reset do ustawien fabrycznych` (od 2027-01-01 bez `assert(0)`, menu działa dalej).
- **ESP32 `NVS` (2027-01-01):** `get_str()` / `get_blob()` mają parametr z rozmiarem bufora; błąd otwarcia NVS daje log zamiast restartu, odczyty zwracają błąd i zostają wartości domyślne (zob. Y5 w `KONTEKST_ZNANE_BUGI.md`).
  - Wywołanie: klawisz `RESET_TO_DEFAULT` = `BUT2_BUT3_BUT4_EQUALIZER_LONG_RELEASED` = **`{'b', 0xa3}`** – przytrzymanie naraz BUT2 + BUT3 + BUT4 + EQ i puszczenie po long press (`menu_bindKeyboardToFunction_buttonDefinitions.h`), bindowany w konstruktorze `radioMenu`.
  - **Decyzja użytkownika 2026-12-07: zostaje `assert` do czasu wdrożenia zapisu ustawień** (EEPROM 24C16 po stronie STM32 / NVS ESP32) – wtedy prawdziwy reset do ustawień fabrycznych.
- **ESP32 – ścieżka awaryjna (istnieje):** `keyboardQueueParameters_isEmergencyResetRequired()` (`main/tasksFunctions/tasksFunctions.cpp`) – gdy klawisza nie da się wysłać do STM32 (np. łącze DOWN), ta sama kombinacja `{'b', 0xa3}` → `pSTORAGE->CAUTION_NVS_ereaseAndInit(10)` (kasuje NVS ESP32, log `Emergency NVS reset`, `Please restart device`). Przy łączu UP kombinacja idzie do STM32 (→ dziś `assert`).

### 1.2 Zapis ustawień przy power off – `todo` (S4a)
- STM32 `radioPowerOff()` (`Core/Src/SileliS_code/device_powerOff.cpp`), sekcja 2: przy łączu UP (`isEsp32LinkUp()`) – `todo: przesłanie danych do zapisu w NVS ESP32 (komenda do ustalenia)` + `todo: detekcja, że ESP32 zapisał NVS (potwierdzenie od ESP32)`. Dziś pusty blok `if`.
- ESP32 `radioPowerOff()` (`main/powerOff/powerOff.cpp`) – `todo: przy łączu DOWN NVS ESP32 zapisuje sam ESP32 (bez STM32) – do ustalenia, co zapisywać`.

### 1.3 Protokół I2C – grupa NVS zarezerwowana, nieobsługiwana
- `I2C_COMMAND_GROUP_NVS 0x02` (`common/comunicationProtocol/comunicationProtocol.h`) – zdefiniowana, brak ramki / podkomend.
- ESP32 parser (`tasksFunctions.cpp`): grupa NVS jest dziś odrzucana jako nieobsługiwana (`I2C_ERR_UNKNOWN_GROUP`, `pData` zwalniany) – tu podpiąć obsługę.

### 1.4 Co już jest zapisywane (ESP32 NVS)
- Tylko zakres wskazówki (kalibracja silnika): `NVS_KEY_MOTOR_BEGIN_OFFSET` / `_END_OFFSET`; klasa `NVS` (`main/NVSeeprom/`). Zakomentowane: `NVS_KEY_IS_INITIALISED`, `NVS_KEY_BLOB_MotorParameters`.
- Biblioteka BT (ESP32-A2DP) używa NVS do parowania (po `--erase-all` 2026-12-06: `BT_AV: NVS OPEN ERROR` przy starcie – parowanie od nowa).

### 1.5 STM32 – brak trwałego zapisu
- Ustawienia radia (bieżące źródło, głośność, EQ, peryferia – `radioMegaStruct`) dziś tylko w RAM. Docelowo EEPROM **24C16** na I2C STM32 (nowy `case` adresu w `i2cMaster::i2cErrorHandler()`) albo przez ESP32 NVS (komenda `I2C_COMMAND_GROUP_NVS`) – do decyzji użytkownika.

---

## 2. DO USTALENIA przy starcie wątku
1. Gdzie trzymać ustawienia radia: EEPROM 24C16 (STM32), NVS ESP32 (przez I2C), czy podział (np. ESP32: silnik, BT; STM32: audio / menu).
2. Co zapisywać i kiedy (power off, zmiana ustawienia z opóźnieniem, oba).
3. Format komendy `I2C_COMMAND_GROUP_NVS` (podkomendy, potwierdzenie zapisu – STM32 czeka na nie w `radioPowerOff()` zamiast stałego czasu).
4. Reset do ustawień fabrycznych: co dokładnie kasuje (24C16, NVS ESP32 – czy także parowanie BT i kalibrację silnika), czy z potwierdzeniem użytkownika, co po resecie (restart radia?).
5. **Menu konfiguracji przy pierwszym uruchomieniu (pomysł użytkownika 2026-12-21, do rozwiązania później):** gdy NVS ESP32 jest pusty (brak konfiguracji – np. przywrócony `NVS_KEY_IS_INITIALISED`), menu dostaje dodatkowe „fikcyjne” pozycje konfiguracyjne (robocze nazwy: strefa FM, pozycjonowanie wskazówki do prawej, pozycjonowanie do lewej …). Po zapisaniu ustawień do NVS – restart urządzenia; przy kolejnych startach tych pozycji już nie ma.
   - Do ustalenia: skąd STM32 wie, że NVS jest pusty (odpowiedź ESP32 przez `I2C_COMMAND_GROUP_NVS`?), co zapisuje (strefa FM, zakres wskazówki – dziś `NVS_KEY_MOTOR_BEGIN_OFFSET` / `_END_OFFSET`), czy reset fabryczny (pkt 4) przywraca to menu; czy dzisiejsze peryferia „Tip calibration Left / Right” (`menu_radioMenu.cpp:116-121`) to część tej konfiguracji.
   - Menu: enum urządzeń z zakresami wartości na grupę (konfiguracja / audio / peryferia) – opis w `KONTEKST_MP3.md` 9.0 (lista konfiguracji budowana tylko przy pustym NVS).
6. **Start na ostatnio używanym urządzeniu audio (użytkownik 2026-12-22):** dziś start ustawiony na sztywno w konstruktorze `radioMenu` (`menu_radioMenu.cpp:65`, wartość tylko testowa). Docelowo: przy zmianie urządzenia audio (lub przy power off) zapis **enuma urządzenia** (`radioDevice_t`, `uint16_t` z zakresami na grupę – `KONTEKST_MP3.md` 9.0), NIE indeksu węzła listy; przy starcie odczyt → walidacja `isAudio()` → odszukanie pozycji węzła o tym enumie → `switchToAudioDevice(pozycja, true)` (przełączanie zostaje po pozycji – decyzja 2026-12-22).
   - Walidacja odczytu: wartość spoza grupy AUDIO (pusty NVS, uszkodzony zapis, urządzenie usunięte z firmware) → urządzenie domyślne (do ustalenia, np. FM).
   - Do ustalenia razem z pkt 1–3: gdzie zapis (24C16 / NVS ESP32), kiedy (każda zmiana czy power off), oraz kolejność startu – odczyt musi być gotowy PRZED konstruktorem `radioMenu` (dziś Init urządzenia startowego wołany w konstruktorze) albo start w dwóch krokach (menu bez urządzenia → odczyt NVS → `setCurrentAudioDevice`).

7. **Wznowienie odtwarzania z nośnika USB / SD po ponownym włączeniu radia (użytkownik 2026-12-22, zasada zmieniona 2026-12-29):**
   - **ZASADA (decyzja użytkownika 2026-12-29): wznowienie tylko wtedy, gdy karta cały czas siedzi w gnieździe. Wyjęcie nośnika zeruje punkt – w RAM i w NVS; ponowne włożenie, także tej samej karty = granie od początku.** Zastępuje decyzję z 2026-12-22 „wyjęcie → zapis do NVS, włożenie → odczyt z NVS”.
   - **Power off** z włożonym nośnikiem (USB i SD osobno): zapis `resumePoint_t` do NVS. Nośnika nie ma → zapis pustego punktu (`serialNumber` = 0).
   - **Power on:** odczyt z NVS tylko raz, dla nośnika wykrytego przy starcie radia. Nośnik włożony później → punkt z NVS pominięty.
   - **Zapisywane w NVS = `fatfsMedia::resumePoint_t` (280 B na nośnik, `device_fatfs.h`):** `serialNumber` (0 = brak punktu), `fileOffset` (64 bit), `fileSize` (64 bit), `filePath[256]` (pełna ścieżka). Wznowienie, gdy zgadza się numer seryjny, plik istnieje i ma ten sam rozmiar; inaczej granie od początku. Jeden punkt na gniazdo. `label` tylko do logów, nie do NVS.
   - W kodzie: `clearData()` zeruje punkt w RAM przy wyjęciu, `serialNumber` wpisuje montowanie. Zapis i odczyt NVS – do zrobienia.
   - **PROPOZYCJA (do decyzji):** zapis do NVS tylko przy power off – punkt w RAM jest wtedy zawsze aktualny (po wyjęciu pusty), więc wyjęcie nośnika nie wymaga ramek do ESP32 i działa także przy łączu DOWN. Po odczycie przy starcie skasować punkt w NVS, żeby po zaniku zasilania bez power off nie wrócił stary.
   - **Ograniczenie:** wyjęcia i włożenia tej samej karty przy WYŁĄCZONYM radiu nie da się wykryć → radio wznowi granie. Inną kartę odrzuci numer seryjny.
   - Do ustalenia: ile czasu po starcie nośnik liczy się jako „wykryty przy starcie”; odczyt wymaga łącza UP i protokołu wieloramkowego.
   - **DECYZJA użytkownika 2026-12-22: w NVS PEŁNA ŚCIEŻKA ostatnio granego pliku, zapis / odczyt w KILKU BLOBACH (na raty).** Powód: limit ramki I2C `I2C_FRAME_MAX_LEN` = 31 B z nagłówkiem (`ESP32_SLAVE_RECEIVE_BUFFER_LEN` 32 = FIFO I2C slave ESP32, `comunicationProtocol.h:43`) → ok. 28 B danych na ramkę; ścieżka do 256 B ≈ 10 ramek na nośnik (USB + SD ≈ 20 przy power off – sprawdzić, czy zdążą przed odcięciem zasilania). Odrzucony wariant: 32-bit skrót ścieżki `fileHash` (24 B, 1 ramka). Zalety ścieżki: wznowienie od razu `f_stat` / `f_open(ścieżka)` (bez skanu, odporne na dograne pliki – indeksy uaktualni pełny skan w tle), pewna identyfikacja pliku. Wznowienie: `serialNumber` zgodny → plik pod ścieżką istnieje → granie od `fileOffset`; potem pełny skan nośnika uaktualnia `totalAudioDirs` / `totalAudioFiles` i indeksy (dirIndex / fileIndex) bieżącego pliku. Krótkie nazwy 8.3 odpadają – exFAT ich nie ma (`_FS_EXFAT 1`).
     - Do zaprojektowania (grupa I2C NVS dziś nieobsługiwana – 1.3): protokół wieloramkowy (klucz / nośnik, numer części, liczba części, suma kontrolna całości, składanie po stronie ESP32 do jednego blobu NVS lub kilka kluczy; odczyt przy starcie – STM32 prosi o kolejne części; zgubiona / zła część → brak punktu wznowienia, granie od początku).
   - Do ustalenia razem z pkt 1–3: gdzie zapis (24C16 / NVS ESP32 – rozmiar: `resumePoint_t` 280 B ×2 nośniki), kiedy aktualizować w czasie grania (tylko power off czy także okresowo – utrata zasilania bez power off).

8. **Zapis do NVS przy WYJŚCIU z urządzenia – WSZYSTKIE urządzenia audio i peryferia (decyzja użytkownika 2026-12-22):**
   - Wyjście z urządzenia (przełączenie VOL / EQU, powrót z peryferiów, power off) → zapis jego danych do NVS: USB / SD – `resume` (nośnik zostaje włożony, więc w RAM punkt NIE jest kasowany – kasuje tylko wyjęcie nośnika, pkt 7; przy przejściu na inne źródło wystarcza RAM, NVS potrzebny dopiero przy power off – propozycja w pkt 7); pozostałe audio (FM, DAB+, AM, Bluetooth, Aux) i peryferia (Treble, Middle, Bass, … Tip calibration) – ich ustawienia / stan.
   - Miejsce w kodzie: funkcja wyjścia urządzenia `xxx_DestroyInit` – istnieje dla wszystkich 18 urządzeń (`menu_radioMenu_audio_*.cpp`, `menu_radioMenu_periphery_*.cpp`, tipCal Left / Right).
   - Do ustalenia: zapis tylko gdy dane się zmieniły (mniej ramek I2C, mniejsze zużycie flash – porównanie z ostatnio zapisanym); klucz NVS na urządzenie (enum `radioDevice_t` – stabilny między buildami); co przy łączu z ESP32 DOWN; czas przełączania (DestroyInit nie może czekać na potwierdzenie zapisu – kopia danych do ramek kolejki TX i dalej); relacja z pkt 6 (ostatnie urządzenie audio) i 1.2 (zapis przy power off).

---

## 3. Powiązane miejsca z `assert` zostawione celowo (inne wątki)
- `radioMenu::menuFunction_volIncrement()` / `menuFunction_volDecrement()` (`menu_radioMenu.cpp`) – obrót enkodera VOL daje tylko log. **Decyzja użytkownika 2026-12-07: zostają do wątku sterownika TDA7419 (procesor audio).**
