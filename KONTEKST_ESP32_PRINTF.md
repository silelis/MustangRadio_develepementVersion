# KONTEKST: Mustang Radio – logi przez task printujący (ESP32 jak STM32), wspólna klasa

> **Dla Claude:** zasady pracy i środowisko – `KONTEKST_I2C.md` (sekcje 0 i 1). Wątek założony 2026-12-15 (polecenie użytkownika). Stan: **analiza + plan, nic nie wdrożone**.

## 1. Po co
- ESP32 `printf` pisze na UART synchronicznie – task, który loguje, czeka, aż znaki wyjdą (przy 115200 ~1 ms / 11 znaków). Blokujący `printf` w tasku „I2C slave rx” gubił ramki STM32 (`KONTEKST_I2C.md`, sekcja 3) – dziś obejście: DIAG tylko dla nieprawidłowości + konsola 921600.
- Cel (użytkownik): **jak na STM32 – `feedPrintf()` tylko wkłada sformatowany tekst do kolejki, wypisuje osobny task o niskim priorytecie**. Task logujący traci mikrosekundy (formatowanie + kopia), nie milisekundy → logi nie wpływają na czasy I2C / BT; można wrócić do szczegółowych logów DIAG.
- Docelowo **JEDNA wspólna klasa** dla STM32 i ESP32 w `common/`.

## 2. Stan obecny
- **STM32** `myPrintfTask` (`Core/{Inc,Src}/SileliS_code/myPrintfTask.{h,cpp}`, ~95 linii): dziedziczy po wspólnej `i2cQueue4DynamicData` (kolejka `i2cFrame_transmitQueue`: `pData` + `dataSize`); `feedPrintf(format, ...)` – `vsnprintf` długości, `new (std::nothrow) char[]`, `vsnprintf`, `QueueSend` (**domyślnie czeka do 700 ms przy pełnej kolejce**; przy niepowodzeniu `QueueSend` sam zwalnia `pData`); `myPrintf(item)` – `HAL_UART_Transmit(huart, ...)` + `"\r\n"`, zwolnienie `pData`. Obiekt `static myPrintfTask printfTaskObject(&huart1, 15)`, `pPrintf`, task `printfTask` (`tskIDLE_PRIORITY`, stos 3×128 słów) w `tasksFunctions.cpp`. Użycia: ~170 × `pPrintf->feedPrintf(...)`.
- **ESP32:** ~100 × `printf` (bez kopii `bt_audio — kopia.cpp`): `bt_audio.cpp` 22, `i2c_engine_slave.cpp` 16, `tasksFunctions.cpp` 14, `i2c_link_stm32.cpp` 11, `NVSeeprom.cpp` 8, `keyboard.cpp` 5, `i2c_engine_master.cpp` 5, `app_main.cpp` 5, `tasksFunctionsBtAudio.cpp` 4, `powerOff.cpp` 3, inne pojedyncze. Logi bibliotek / IDF (`ESP_LOGx`, ESP32-A2DP) – zostają bez zmian (poza zakresem).
- Wspólne pliki: ESP32 kompiluje `main/common/...` przez `main/CMakeLists.txt`; STM32 – linki w `.project` (`PARENT-2-PROJECT_LOC/01_ESP32/HMI_and_bluetooth/main/common/...`), nowy plik .cpp → także `Debug/.../subdir.mk` + `objects.list` (albo Refresh w CubeIDE).

## 3. Ocena: ile roboty (odpowiedź na pytanie użytkownika)
- **Wspólna klasa – mało** (klasa jest mała, kolejka już wspólna). Różni się tylko wyjście: STM32 `HAL_UART_Transmit(huart, …)`, ESP32 `fwrite` / `fputs` na `stdout` (task printujący może blokować – ma niski priorytet). Rozdzielenie jak w `comunicationProtocol.h`: `#ifdef ESP_PLATFORM` / `__ARM_ARCH` (konstruktor: STM32 `UART_HandleTypeDef*`, ESP32 bez parametru UART) – bez nowych klas pośrednich.
- **Wdrożenie na ESP32:** obiekt + task + zamiana ~100 `printf` – mechaniczna, ale do przejrzenia: końcówki `\n` (klasa dokleja `\r\n` – usunąć `\n` z formatów albo obcinać w `feedPrintf`), miejsca, gdzie log musi wyjść natychmiast.
- Szacunek: P1 + P2 (niżej) – jedna sesja z testami; P3 – druga (mechaniczna, test regresji całości).

## 4. Do ustalenia z użytkownikiem (przed diffem P1)
1. **Czekanie przy pełnej kolejce:** dziś STM32 czeka do 700 ms (task logujący może stać – ten sam problem co na ESP32, tylko rzadziej). Propozycja: `feedPrintf` z czekaniem 0 + licznik pominiętych logów, wypisywany przez task printujący („N log(s) dropped”) – zmiana zachowania także na STM32.
2. **Pamięć:** dziś `new char[]` na każdy log (STM32 – sterta z blokadą `__malloc_lock`, OK). Alternatywa: stały bufor w elemencie kolejki (bez sterty, kolejka większa w RAM). Propozycja: zostawić `new` (wzorzec STM32), długość kolejki z `#define` w `hwConfigFile.h` każdej strony.
3. **Miejsca zostające przy bezpośrednim `printf` na ESP32:** ISR (nie ma), start przed utworzeniem obiektu / taska (`app_main` – pierwsze logi), ścieżka power off tuż przed odcięciem zasilania (log musi wyjść – albo czekanie na pustą kolejkę), panic / `assert` (IDF wypisuje sam). Propozycja: `pPrintf == nullptr` → nie logować przez klasę (wywołujący używa `printf`), lista wyjątków w opisie kroku.
4. **Nazwa i miejsce:** `common/myPrintfTask/myPrintfTask.{h,cpp}` (nazwa bez zmian – ~170 użyć na STM32 zostaje), stare pliki STM32 usunięte po przeniesieniu (pytanie o zgodę – zasada 4).
5. **Konsola ESP32 po wdrożeniu:** zostaje 921600 (szybszy task printujący, mniej pominiętych logów) – czy wrócić do 115200? Propozycja: zostaje 921600.
6. Priorytet taska printującego ESP32: `tskIDLE_PRIORITY + 1` (jak STM32 – `tskIDLE_PRIORITY`; na ESP32 `+0` = idle, przy BT może nie dostawać CPU) – do potwierdzenia.

## 5. Plan (każdy krok: diff → akceptacja → build obu → test na sprzęcie)
- **P1 – wspólna klasa, STM32 bez zmiany zachowania:** przeniesienie `myPrintfTask` do `common/myPrintfTask/`, `#ifdef` wyjścia, link w `.project` STM32 + makefile Debug, ESP32 `CMakeLists.txt` (kompilowana, jeszcze nieużywana). Test: STM32 logi jak dotąd; build ESP32.
- **P2 – ESP32: obiekt + task + logi tasków wrażliwych na czas:** `static myPrintfTask` + `pPrintf` w `taskFunctionsStaticHandlersInit()`, task printujący w `app_main`; zamiana `printf` w I2C (slave rx / tx, łącze, parser) i BT (task BT, callbacki). Test: resety STM32 / ESP32 na BT (led3, 0 × `NOT to me`), logi kompletne i w kolejności; opcjonalnie próba z przywróconymi DIAG w tasku rx.
- **P3 – reszta `printf` ESP32** (NVS, klawiatura, silnik, MCP23008, power off – wg wyjątków z pkt 4.3). Test regresji: start, klawisze, silnik, power off, BT.
- **P4 (opcjonalnie):** decyzja o ponownym włączeniu szczegółowych DIAG w tasku rx; usunięcie obejść (`KONTEKST_BLUETOOTH.md` – PAMIĘTAĆ o logach DIAG).
