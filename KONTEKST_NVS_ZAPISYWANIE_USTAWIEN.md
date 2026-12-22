# KONTEKST: Mustang Radio – NVS / zapisywanie ustawień radia (w tym reset do ustawień fabrycznych)

> **Dla Claude:** przeczytaj ten plik ORAZ `KONTEKST_I2C.md` (zasady pracy – sekcja 0, środowisko i testy – sekcja 1, łącze STM32 ↔ ESP32 – sekcje BIEŻĄCE / ZROBIONE). Zasady pracy z głównego pliku obowiązują także tutaj.
> Utworzony 2026-12-07 na prośbę użytkownika. Wątek NIE jest jeszcze rozpoczęty – plik zbiera stan i miejsca w kodzie, które czekają na ten wątek.

---

## 1. STAN (2026-12-07)

### 1.1 Reset do ustawień fabrycznych – NIE WDROŻONY (tylko `assert`)
- **STM32:** `radioMenu::menuFunction_resetToDefaultLongPress()` (`Core/Src/SileliS_code/menu_radioMenu.cpp`, ~326) – dziś tylko log `Dorobic reset do ustawien fabrycznych` + `vTaskDelay(2000)` + **`assert(0)`** (zatrzymuje task menu STM32).
  - Wywołanie: klawisz `RESET_TO_DEFAULT` = `BUT2_BUT3_BUT4_EQUALIZER_LONG_RELEASED` = **`{'b', 0xa3}`** – przytrzymanie naraz BUT2 + BUT3 + BUT4 + EQ i puszczenie po long press (`menu_bindKeyboardToFunction_buttonDefinitions.h`), bindowany w konstruktorze `radioMenu`.
  - **Decyzja użytkownika 2026-12-07: zostaje `assert` do czasu wdrożenia zapisu ustawień** (EEPROM 24C16 po stronie STM32 / NVS ESP32) – wtedy prawdziwy reset do ustawień fabrycznych.
- **ESP32 – ścieżka awaryjna (istnieje):** `keyboardQueueParameters_isEmergencyResetRequired()` (`main/tasksFunctions/tasksFunctions.cpp`) – gdy klawisza nie da się wysłać do STM32 (np. łącze DOWN), ta sama kombinacja `{'b', 0xa3}` → `pSTORAGE->CAUTION_NVS_ereaseAndInit(10)` (kasuje NVS ESP32, log `Emergency NVS reset`, `Please restart device`). Przy łączu UP kombinacja idzie do STM32 (→ dziś `assert`).

### 1.2 Zapis ustawień przy power off – `todo` (S4a)
- STM32 `radioPowerOff()` (`Core/Src/SileliS_code/device_powerOff.cpp`), sekcja 2: przy łączu UP (`isEsp32LinkUp()`) – `todo: przesłanie danych do zapisu w NVS ESP32 (komenda do ustalenia)` + `todo: detekcja, że ESP32 zapisał NVS (potwierdzenie od ESP32)`. Dziś pusty blok `if`.
- ESP32 `radioPowerOff()` (`main/powerOff/powerOff.cpp`) – `todo: przy łączu DOWN NVS ESP32 zapisuje sam ESP32 (bez STM32) – do ustalenia, co zapisywać`.

### 1.3 Protokół I2C – grupa NVS zarezerwowana, nieobsługiwana
- `I2C_COMMAND_GROUP_NVS 0x02` (`common/comunicationProtocol/comunicationProtocol.h`) – zdefiniowana, brak ramki / podkomend.
- ESP32 parser (`i2cReceivedDataParser`, `tasksFunctions.cpp` ~644): `case I2C_COMMAND_GROUP_NVS: assert(0);` – **UWAGA (mapa `pData`, `KONTEKST_I2C.md`): `pData` NIE jest tu zwalniany** – przy wdrożeniu dodać zwolnienie / przekazanie dalej.

### 1.4 Co już jest zapisywane (ESP32 NVS)
- Klasa `NVS` (`main/NVSeeprom/NVSeeprom.{h,cpp}`) – `set_/get_` i8…u64, str, blob; `CAUTION_NVS_ereaseAndInit()`.
- Klucze (`comunicationProtocol.h`): `NVS_KEY_MOTOR_BEGIN_OFFSET {0x01,0x02}`, `NVS_KEY_MOTOR_END_OFFSET {0x01,0x03}` – zakres wskazówki (kalibracja silnika, `tasksFunctionsStepperMotor.cpp`). Zakomentowane: `NVS_KEY_IS_INITIALISED`, `NVS_KEY_BLOB_MotorParameters`.
- Biblioteka BT (ESP32-A2DP) używa NVS do parowania (po `--erase-all` 2026-12-06: `BT_AV: NVS OPEN ERROR` przy starcie – parowanie od nowa).

### 1.5 STM32 – brak trwałego zapisu
- Ustawienia radia (bieżące źródło, głośność, EQ, peryferia – `radioMegaStruct`) dziś tylko w RAM. Docelowo EEPROM **24C16** na I2C STM32 (osobny `case` w przyszłym `i2cErrorHandler()` – `KONTEKST_I2C.md`, „pełna obsługa błędów I2C”) albo przez ESP32 NVS (komenda `I2C_COMMAND_GROUP_NVS`) – do decyzji użytkownika.

---

## 2. DO USTALENIA przy starcie wątku
1. Gdzie trzymać ustawienia radia: EEPROM 24C16 (STM32), NVS ESP32 (przez I2C), czy podział (np. ESP32: silnik, BT; STM32: audio / menu).
2. Co zapisywać i kiedy (power off, zmiana ustawienia z opóźnieniem, oba).
3. Format komendy `I2C_COMMAND_GROUP_NVS` (podkomendy, potwierdzenie zapisu – STM32 czeka na nie w `radioPowerOff()` zamiast stałego czasu).
4. Reset do ustawień fabrycznych: co dokładnie kasuje (24C16, NVS ESP32 – czy także parowanie BT i kalibrację silnika), czy z potwierdzeniem użytkownika, co po resecie (restart radia?).
5. **Menu konfiguracji przy pierwszym uruchomieniu (pomysł użytkownika 2026-12-21, do rozwiązania później):** gdy NVS ESP32 jest pusty (brak konfiguracji – np. przywrócony `NVS_KEY_IS_INITIALISED`), menu dostaje dodatkowe „fikcyjne” pozycje konfiguracyjne (robocze nazwy: strefa FM, pozycjonowanie wskazówki do prawej, pozycjonowanie do lewej …). Po zapisaniu ustawień do NVS – restart urządzenia; przy kolejnych startach tych pozycji już nie ma.
   - Do ustalenia: skąd STM32 wie, że NVS jest pusty (odpowiedź ESP32 przez `I2C_COMMAND_GROUP_NVS`?), co zapisuje (strefa FM, zakres wskazówki – dziś `NVS_KEY_MOTOR_BEGIN_OFFSET` / `_END_OFFSET`), czy reset fabryczny (pkt 4) przywraca to menu; czy dzisiejsze peryferia „Tip calibration Left / Right” (`menu_radioMenu.cpp:116-121`) to część tej konfiguracji.
   - Menu: enum urządzeń z zakresami wartości na grupę (konfiguracja / audio / peryferia) – opis w `KONTEKST_MP3.md` 9.0 (lista konfiguracji budowana tylko przy pustym NVS).
6. **Start na ostatnio używanym urządzeniu audio (użytkownik 2026-12-22):** dziś start ustawiony na sztywno w konstruktorze `radioMenu` (`menu_radioMenu.cpp:63`, wartość tylko testowa). Docelowo: przy zmianie urządzenia audio (lub przy power off) zapis **enuma urządzenia** (`radioDevice_t`, `uint16_t` z zakresami na grupę – `KONTEKST_MP3.md` 9.0), NIE indeksu węzła listy; przy starcie odczyt → walidacja `isAudio()` → odszukanie pozycji węzła o tym enumie → `switchToAudioDevice(pozycja, true)` (przełączanie zostaje po pozycji – decyzja 2026-12-22).
   - Walidacja odczytu: wartość spoza grupy AUDIO (pusty NVS, uszkodzony zapis, urządzenie usunięte z firmware) → urządzenie domyślne (do ustalenia, np. FM).
   - Do ustalenia razem z pkt 1–3: gdzie zapis (24C16 / NVS ESP32), kiedy (każda zmiana czy power off), oraz kolejność startu – odczyt musi być gotowy PRZED konstruktorem `radioMenu` (dziś Init urządzenia startowego wołany w konstruktorze) albo start w dwóch krokach (menu bez urządzenia → odczyt NVS → `setCurrentAudioDevice`).

---

## 3. Powiązane miejsca z `assert` zostawione celowo (inne wątki)
- `radioMenu::menuFunction_volIncrement()` / `menuFunction_volDecrement()` (`menu_radioMenu.cpp` ~312 / ~319) – obrót enkodera VOL = `assert(0)` (zatrzymuje task menu STM32). **Decyzja użytkownika 2026-12-07: zostają do wątku sterownika TDA7419 (procesor audio).**
