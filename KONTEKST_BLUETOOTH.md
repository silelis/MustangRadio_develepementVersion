# KONTEKST: Mustang Radio – wątek BLUETOOTH (sterowanie BT ze STM32, dioda statusu BT)

> **Dla Claude:** przeczytaj ten plik ORAZ `KONTEKST_I2C.md` (zasady pracy – sekcja 0, środowisko i procedura testów sprzętowych – sekcja 1, stan łącza STM32 ↔ ESP32 – sekcja BIEŻĄCE / ZROBIONE). Zasady pracy z głównego pliku obowiązują także tutaj.
> Utworzony 2026-12-06 (wydzielony z `KONTEKST_I2C.md`). Wątek BT – na `main` (decyzja użytkownika 2026-12-15; `poprawa-i2c` scalona).
> Przed commitem w wątku BT aktualizuj TEN plik (zrobione → krótko do „ZROBIONE – BT”).

> **!!! NA SAMYM POCZĄTKU WĄTKU BT – TEST ZE SŁUCHAWKAMI / TELEFONEM (ustalenie użytkownika 2026-12-07):** użytkownik puszcza muzykę z telefonu przez BT (odsłuch ze słuchawkami / głośnikiem), Claude ZATRZYMUJE STM32 (OpenOCD stlink `halt`, sesja z `tcl_port`, potem `resume` – procedura: `KONTEKST_I2C.md`, sekcja 1). Sprawdzić: (1) ESP32 po ~5 s loguje `link DOWN (no KEEPALIVE from STM32)` i `I2S pins high impedance mode had been initialized`; (2) **muzyka gaśnie** (potwierdza użytkownik); (3) po wznowieniu STM32 łącze wraca (SYNC → UP → ReturnInit) – zanotować, czy BT zostaje wyciszony (oczekiwane do czasu BT On ze STM32 – krok B2). Wynik zapisać tutaj przed dalszymi krokami.

---

## 1. Sterowanie BT ze STM32 – kontekst do pisania funkcji BT

> Ustalone 2026-12-06: na gałęzi `poprawa-i2c` NIE robimy obsługi BT (tylko łącze: M1, S3, S4, S5). Ten rozdział = punkt startowy wątku BT.

### 1.0 Stan wyjściowy i ustalone zasady
- **Co już jest:**
  - ESP32 `bt_audio_sink` (`main/bt_audio/bt_audio.{h,cpp}`) – A2DP sink (ESP32-A2DP + arduino-audio-tools), On/Off, stan w `btConnectionState`, wysyłka stanu do STM32 `sendToMaster*()` (opis w ZROBIONE);
  - STM32 `btAudioDevice` (`device_btAudio.{h,cpp}`) – TYLKO odbiór stanu (`processReceivedData()`, gettery `is...()`), stan w `radioStruct.audioDevices.bluetooth`;
  - menu STM32: węzeł „Bluetooth” → `radioMenuAudioBluetooth_Init / _ReturnInit / _DestroyInit` (`menu_radioMenu_audio_bluetooth.cpp`) – szkielet (logi).
- **ZNANY PROBLEM (punkt startowy):** ESP32 SAM włącza BT przy starcie (`app_main.cpp`: `testBT.btAudioDeviceOn()` po `linkWaitForUp()`), a STM32 nie ma komend do ESP32 → po restarcie STM32 BT może grać, choć wybrane jest np. FM (było tak przed zmianami łącza).
- **ZASADA (użytkownik 2026-12-06): BT gra tylko na polecenie STM32.**
  - ESP32 po starcie NIE włącza BT sam – obiekt BT tworzony po łączu UP, ale zostaje Off;
  - ESP32 po wykryciu restartu STM32 (nowy boot ID w `SYNC`, od R2: `stm32Link::handleSync()`) → **BT Off** i czeka na polecenie;
  - **ESP32 po wykryciu UTRATY łącza (link DOWN: brak KEEPALIVE – S4b1, błędy wysyłki / CRC z rzędu – S4b3, `stm32Link::setDown()`) → OD RAZU BT Off, najpierw piny I2S w high-Z** (ustalenie użytkownika 2026-12-07). Powód: wspólna szyna I2S do DAC – STM32 mógł się podnieść / działać dalej i przełączyć na INNE źródło nadające po I2S (FM, DAB, USB, SD…); dwa nadajniki na jednej szynie = zwarcie wyjść / uszkodzenie przetwornika I2S → DAC. ESP32 w DOWN nie wie, co robi STM32, więc zakłada najgorsze. Po powrocie łącza (UP) BT włącza ponownie TYLKO STM32 (`radioMenuAudioBluetooth_ReturnInit` → BT On, gdy BT jest wybranym źródłem).
  - **ESP32 przy lokalnym power off (`powerOff.cpp` `radioPowerOff()`, S4b1) → najpierw high-Z I2S + BT Off, dopiero potem MCP23008 GP1** – to samo uzasadnienie (przy zasilaniu z USB ESP32 i STM32 mogą żyć dalej).
  - **STAN (S4b1a, 2026-12-07): na szybko zrobione TYLKO high-Z pinów I2S** – `bt_audio_sink::i2sHighImpedanceEnabled(I2S_PIN_BCK, I2S_PIN_WS, I2S_PIN_DATA)` (statyczna, `gpio_config`) w `stm32Link::setDown()` i w `powerOff.cpp` `radioPowerOff()` przed GP1. **DO ZROBIENIA w wątku BT: wyłączenie Bluetootha (BT Off, A2DP `end()`) przy DOWN i przy lokalnym power off** – przez task BT (B1/B2), nie w tasku timerów. Skutek obecnego stanu: po utracie i powrocie łącza BT zostaje wyciszony (piny high-Z, A2DP dalej działa) aż do BT On ze STM32 (B2) albo restartu ESP32.
  - Wykonanie: `setDown()` jest wołane z tasku timerów / parsera / wysyłki – BT Off (długie operacje A2DP) NIE w tych taskach, tylko zlecenie do taska BT (B1: kolejka + task BT), ale **high-Z pinów I2S natychmiast** (`setI2sPinsState()` – szybka operacja na GPIO; sprawdzić, czy bezpieczna z innego tasku niż BT, ew. tylko flaga + task BT z najwyższym priorytetem). Do ustalenia przy diffie (krok B2 albo osobny krok zaraz po S4b1 – zapytać użytkownika).
  - STM32: **`radioMenuAudioBluetooth_ReturnInit` wysyła BT On**, **`radioMenuAudioBluetooth_DestroyInit` wysyła BT Off** (przed przejściem do następnego źródła czekać na `highZenabled` / OFF – wspólna szyna I2S do DAC).
    Dlaczego w `ReturnInit`: re-init po restarcie dowolnej strony i start radia z BT jako domyślnym źródłem wołają `ReturnInit` aktywnego urządzenia (po M1/S3: `curretDevice->execCurrentReturnInit()` po łączu UP) – BT włączy się tylko, gdy jest wybrany.
- **Zależności od łącza (`KONTEKST_I2C.md`, sekcja BIEŻĄCE):** w stanie DOWN ramki BT są odrzucane na bramkach (obie strony) – stan BT jest informacją o STANIE, liczy się ostatni → po UP migawka (`sendToMaster*()` wszystkie po kolei); `sendToMaster*()` już bez `assert` (log przy pominięciu). Komendy STM32 → ESP32 w DOWN odpadają na bramce STM32 – po UP `ReturnInit` wyśle je ponownie.
- **Dioda statusu BT** – rozdział 2 niżej, kroki 2–7; dioda tylko dla aktywnego źródła.

### 1.1 Kroki wątku BT (propozycja, każdy z testem)
- **B1 – protokół + ESP32 odbiór:** ramka STM32 → ESP32 `I2C_COMMAND_GROUP_BTAUDIO` z podkomendami KOMEND (osobna numeracja od `BT_SUBCOMMAND_STATE_*`, np. `BT_SUBCOMMAND_CMD_DEVICE_ON_OFF`, `BT_SUBCOMMAND_CMD_AUDIO` z `bt_AudioCommand`, `BT_SUBCOMMAND_CMD_STATE_REQUEST`) – `#define` + ewent. pole unii w `btAudioStruct`; `static_assert` ramki już jest (`i2cFrame_btAudio`).
  ESP32: `case I2C_COMMAND_GROUP_BTAUDIO` w parserze `i2cReceivedDataParser` → kolejka + task BT (wzorzec: LED – `Leds_backlight`: `ParserDataToLedsDataQueue`, `QueueSendDataToLedTask()`, `vTaskResume(handlerTask_ledDisplay)`; silnik – `StepperOptoPowerOFF` + task `stepperMotorDataParser`) – NIE wykonywać On/Off w tasku parsera (długie operacje BT). `pData` przekazany do kolejki zwalnia task BT.
  Obiekt BT: z lokalnego `testBT` w `app_main` → `static bt_audio_sink btAudioObject(...); pBtAudio = &btAudioObject;` (jak `pMotor`/`pLedDisplay`), żeby parser/task miał dostęp.
- **B2 – zasada „BT na polecenie STM32”:** ESP32 bez auto-On; Off po restarcie STM32; **high-Z I2S + Off od razu po utracie łącza (link DOWN) i przy lokalnym power off ESP32** (1.0); STM32 `btAudioDevice`: metody wysyłające komendy przez `pi2cMaster->getTransmitQueue()` (wzorzec `ledsController` / `StepperOptoPowerOFF`); `radioMenuAudioBluetooth_ReturnInit` → On, `_DestroyInit` → Off.
- **B3 – komendy odtwarzania i klawisze:** Play/Stop/Pause/Next/Previous/FF/Rew (`bt_AudioCommand` → metody `btAudio*` w `bt_audio_sink`, dziś `protected`; guardy przy BT Off już są); bindowanie klawiszy w `radioMenuAudioBluetooth_ReturnInit`; zabezpieczenia po OBU stronach (STM32 nie wysyła przy BT niepołączonym).
- **B4 – żądania stanu i reakcje:** `get...()` na STM32 = TYLKO żądanie (odpowiedź asynchronicznie: parser → struktura → `is...()`; jak potwierdzić odpowiedź – do ustalenia); reakcja na rozłączenie telefonu; odpytywanie stanu przy braku połączenia; błędy połączenia z telefonem (nieudany reconnect, `ESP_AVRC_PLAYBACK_ERROR`, rozłączenie w trakcie grania) – co raportować do STM32 i jak pokazać (menu / dioda).
- Opcjonalnie: metadane, głośność, pozycja – nowe podkomendy stanu, jeśli STM32 potrzebuje.

### 1.2 Zasady przy pisaniu funkcji BT
- **Wersja ESP-IDF i biblioteki BT (decyzja użytkownika 2026-12-09, ostateczna):** zostaje **ESP-IDF 5.2.8** i **ESP32-A2DP 1.8.8** (+ arduino-audio-tools 1.2.1) – szczegóły i uzasadnienie: `KONTEKST_I2C.md`, sekcja 5. Skutek: **tylko kodek SBC** (jedyny działający z każdym telefonem i każdym ESP32). Na przyszłość: lepsze kodeki = ESP-IDF ≥ 6.1 + ESP32-A2DP ≥ 1.8.12 (AAC gotowy; aptX / LDAC – własne dekodery, sprawdzić, czy 6.1 pozwala rejestrować kodeki producenta; `cfint/esp32-a2dp-sink` = łatany ESP-IDF 5.1.4 – odpada); kodeki zgłaszać tylko po udanej próbnej inicjalizacji dekodera **przy każdym starcie (bez NVS)**, SBC zawsze, kodek, który nie nadąża – blokada tylko w RAM do końca sesji.
  **Próba 2026-12-15 (cofnięta, decyzja użytkownika: zostaje obecny build):** ESP32-A2DP 1.8.12 + arduino-audio-tools 1.3.0 z ESP-IDF 5.2.8 – konfiguracja CMake pada: audio-tools ≥ 1.3.0 wymaga bezwarunkowo `esp_driver_gpio` / `esp_driver_ledc` (są od ESP-IDF 5.3). Nasze kopie bibliotek = migawki `main` autora tuż po 1.8.8 / 1.2.1, bez lokalnych poprawek (flagi `-Wno-error -fpermissive` w `ESP32-A2DP/CMakeLists.txt` – od autora, u niego usunięte 2026-06-01).
- **High-Z I2S odporne na aktualizację biblioteki (wymóg użytkownika 2026-12-09):** obsługę high-Z pinów I2S (start, wyłączanie BT, utrata łącza / brak keep-alive, power off) zakodować **w naszej klasie BT**, tak aby przyszła aktualizacja ESP32-A2DP **nie wymagała zmian w tej obsłudze**: nasza klasa dziedziczy po `BluetoothA2DPSink` (już jest `BluetoothA2DPSinkExt : public BluetoothA2DPSink` w `bt_audio.h`) i to w niej / w `bt_audio_sink` jest całe sterowanie pinami; **nie modyfikować plików biblioteki w `Components/ESP32-A2DP`**, korzystać tylko z publicznego / chronionego API. Do zaprojektowania w wątku BT (np. nadpisanie metod start / end / callbacku stanu tak, by high-Z było przed i po każdej operacji biblioteki na I2S).
- **Aktualizacja biblioteki BT / zmiana ESP-IDF (wymóg użytkownika 2026-12-09):** jeśli zmiana ESP-IDF (analiza w `KONTEKST_I2C.md`, sekcja 5) wymaga aktualizacji ESP32-A2DP / arduino-audio-tools albo zmian w `bt_audio.cpp` – **zachować high-Z pinów I2S: na początku (start ESP32, przed i w konstruktorze `bt_audio_sink`), podczas wyłączania BT (przed Off) i przy braku keep-alive / utracie łącza (`stm32Link::setDown`) oraz przy lokalnym power off** – tak jak jest teraz. Sprawdzić, czy nowa wersja biblioteki nie przejmuje pinów I2S sama (np. w `begin()` / `start()`); test na sprzęcie wszystkich przypadków.
- Callbacki biblioteki A2DP (ESP32) – tylko zapis do `btConnectionState` + metoda wysyłająca; nic blokującego w callbacku.
- Każda ramka BT: `= {}` (zerowanie – padding w CRC), nagłówek przez `seti2cFrame_btAudioHeaderData()`, `pData` jako `char[]` z `new (std::nothrow)`; właściciel `pData` wskazany w każdym kroku (zasada 13).
- Kolejka TX ESP32 ma 20 ramek, `i2cSendDataToTransisionQueue()` czeka max 10 ms – nie zasypywać seriami (start BT dawniej wrzucał ~11 ramek naraz).
- High-Z pinów I2S ZAWSZE przed OFF (wymóg sprzętowy – wspólna szyna I2S do DAC); jedyne miejsce zmiany stanu pinów: `setI2sPinsState()`. **Także przy utracie łącza ze STM32 i przy lokalnym power off ESP32 – od razu (1.0).**
- Na STM32 parser przetwarza ramki BT w locie (bez kolejki) – w parserze tylko zapis stanu i log; reakcje w menu.
- Test na sprzęcie po każdym kroku (procedura: `KONTEKST_I2C.md`, sekcja 1) + test z telefonem robi użytkownik.

### 1.3 TEST NA SPRZĘCIE (do zrobienia przy okazji)
- Start radia: printf, ping ESP32, LED, stepper, klawiatura/enkodery, menu, NVS na ESP32.
- Mutexy: EQ → powrót po ~12 s do tego samego urządzenia; długie EQ (powrót od razu); krótkie VOL w EQ (następne urządzenie); kilka cykli; ESP32: podświetlenie, mignięcie przy klawiszu, diody po ramkach LED.
- BT odbiór na STM32: log `BT audio device log: ...` przy On, połączeniu telefonu, play/pause, rozłączeniu.
- BT na ESP32: On → telefon łączy się → Off (telefon traci radio z listy, STM32 dostaje DISCONNECTED/STOPPED/piny/OFF); On ponownie (auto-reconnect); podwójne On / Off; kolejność high-Z → OFF.
- Przy każdym teście: brak `TIMEOUT_IN_TRANSMITION` i `RX/TX frame length out of range` w logach.

### 1.4 Usunięcie BTstack – ZROBIONE 2026-12-15 (opis w ZROBIONE – BT)

---

## 2. Dioda statusu (`errorLed`) dla BT – STM32 (dawny PRIORYTET 1, odłożony na wątek BT)

Marker: `//#error Tutaj dać świecenie LED trzeciego` (zakomentowany przez użytkownika) w `device_btAudio.cpp` ~94 (`case BT_SUBCOMMAND_STATE_CONNECTION`). Trzecia dioda (`ledsController::errorLed`) = **dioda statusu**: BT → stan połączenia; AM/FM/DAB → „Active antena”; SD/USB → „Media In” (komentarze w `radioMenuAudio*_ReturnInit`).
**Zasada:** dioda statusu pokazuje stan TYLKO aktualnie granego źródła. Ramka stanu od nieaktywnego źródła zapisuje się do struktury, diody NIE zmienia. Przy przełączeniu źródła dioda ustawiana od nowa (`ReturnInit`/`Init`).
Uwaga: w stanie DOWN łącza 3. dioda = karuzela ESP32 (`KONTEKST_I2C.md`, sekcja BIEŻĄCE).
**Kolejność obiektów w `initTaskFunctions()` (`tasksFunctions.cpp`):** `pi2cMaster` (w `startUpTask_initTaskFunctions`) → `pESP32` → `pHmiLeds` → `pStepperMotor` → `pBtAudio` → taski I2C (odbiór, nadawanie, `esp32IntReq`, parser, `i2cLink`) → `pRadioMenu` + jego taski. Najpierw WSZYSTKIE obiekty urządzeń ESP32, potem taski; przyszłe AM/FM/DAB/SD/USB – za BT. Konstruktory `ledsController`, `StepperOptoPowerOFF`, `btAudioDevice` są pasywne.
**Kroki (każdy osobno: diff → akceptacja):**
2. **NASTĘPNY:** mutex w `ledsController` – ustawienie diody + wysyłka chronione razem (menu i parser). Nazwy z „Mutex”. API: A – publiczne take/give z timeoutem (rekomendacja), B – metody z mutexem w środku.
3. Timeout wysyłki diod jako parametr (domyślnie dzisiejszy), parser woła z 0.
4. Konstruktor `btAudioDevice(btAudioState*, ledsController*)` + `assert` + wywołanie w `tasksFunctions.cpp`.
5. Flaga „BT aktywnym źródłem” w `btAudioDevice`: true w `radioMenuAudioBluetooth_Init`, false w `_DestroyInit` (do ustalenia: własna flaga czy bieżący węzeł audio w `radioMenu`).
6. `device_btAudio.cpp` ~94: gdy BT aktywny – dioda wg stanu połączenia, wysyłka z timeoutem 0, błąd → log; usunąć marker `//#error`.
7. `radioMenuAudioBluetooth_ReturnInit`: dioda wg `isConnectionState()`.
8. Później ten sam wzorzec: Active antena (AM/FM/DAB), Media In (SD/USB).
- `errorLed` → `statusLed`: pominąć albo na końcu, osobny krok. Kolory (potwierdzić przy kroku 6): CONNECTED – niebieski ciągły; CONNECTING / DISCONNECTING – miga niebieski/czarny; DISCONNECTED – zgaszona.

---
---

## ZROBIONE – BT (fakty potrzebne dalej)

### ESP32 – BTstack usunięty (2026-12-15, decyzja użytkownika: tylko ESP32-A2DP + Bluedroid ESP-IDF)
- Usunięte: przełącznik `USED_BLUETOOTH_STACK` / `USE_BTSTACK` / `USE_ESP32A2DP` (`hwConfigFile.h`, bloki `#if` w `app_main.cpp`), `main/a2dpSikn/`, `Components/btstack/`, `btstack` z `REQUIRES` i `a2dp_sink_demo.cpp` z `SRCS` (`main/CMakeLists.txt`), `CONFIG_BTSTACK_AUDIO` (`sdkconfig`, `sdkconfig.defaults`; opcje `CONFIG_BTDM_*` zostają – potrzebne Bluedroid). `idf.py reconfigure build` OK.
- Wątek BT prowadzony na `main` (gałąź `poprawa-i2c` była już scalona – lokalnie usunięta).
- **Test 2026-12-15 – start BT BEZ `waitForUp()` (app_main, BT nadal auto-On):** STM32 zatrzymany (OpenOCD halt) przy starcie ESP32 + 3 resety samego ESP32 przy działającym STM32 → **brak panic / assert / restartu**; ramki BT w DOWN odrzucane na bramce (`link DOWN - N frame(s) dropped (last group 0x05)`, `BT audio: ... frame not sent`), łącze wstaje normalnie (SYNC → UP). **ALE:** bez łącza BT się włącza i zdejmuje high-Z z I2S; użytkownik połączył telefon w trakcie karuzeli DOWN – BT grał (`PLAYING`) przy zatrzymanym STM32; po wznowieniu STM32 wybrał USB (`USB ReturnInit`), a ESP32 dalej nadawał po I2S, a STM32 nie dostał żadnego stanu BT (ramki zgubione w DOWN, brak migawki po UP) = konflikt na wspólnej szynie I2S. Wniosek: `waitForUp()` dla I2C zbędne, ale usuwać RAZEM z auto-On (B2: BT On tylko z komendy STM32, migawka stanu po UP).
- **Biblioteka przejmuje piny I2S (test 2026-12-15):** po high-Z (łącze DOWN, BT nadal On) ponowne połączenie telefonu przywróciło dźwięk – ESP32-A2DP / audio-tools przy starcie strumienia same konfigurują I2S, z pominięciem `setI2sPinsState()` (stan w obiekcie nadal `highZenabled`). Samo high-Z chroni szynę tylko przy BT Off → B1c.

### STM32 – odpinanie klawiszy urządzeń przy zmianie urządzenia (2026-12-15)
- `bindKeyboardToFunction::buildExecutableButtonsArrayEmpty()` (istniejąca; zeruje klawisze urządzeń [7..25], globalne [0..6] + wirtualne zostają) wołana w `radioMenu` przy każdej zmianie urządzenia: `setCurrentAudioNodeIndex()` (przed DestroyInit), `menuFunction_equButShortPressed()` (następne peryferium), `menuFunction_volButShortPressed()` (następne audio), `menuFunction_swithPeripheryDeviceToAudioDevice()` (wyjście z peryferiów: timeout, długie EQ, VOL). Wejście w peryferia – BEZ czyszczenia (decyzja użytkownika: nie prosił; klawisze audio działają w menu EQ). Urządzenie wiąże swoje klawisze w ReturnInit. Test (klawisze, logger): VOL ×3, BUT2–4 krótko / długo (`no function binded`), timeout, długie EQ, VOL z peryferium ✅.
- ST-Link: `STM32_Programmer_CLI -c port=SWD mode=HOTPLUG shared` (ST-LINK Server, port 7184) – wgranie OK; czy działa przy OTWARTYM CubeIDE – nie sprawdzone (IDE zamknięte w trakcie). Bez `shared` przy otwartym CubeIDE: `failed to erase memory`.

### ESP32 – task BT i komendy STM32 → ESP32 (B1a / B1b / B1c, 2026-12-15) – strona ESP32 kroku B2 GOTOWA
- **NASTĘPNY: B2 po stronie STM32** – użytkownik wyjaśni, jak ma wyglądać (2026-12-15); moja propozycja (NIE zaakceptowana, tylko punkt wyjścia): `btAudioDevice` z kolejką TX (`pi2cMaster->getTransmitQueue()`, wzorzec `StepperOptoPowerOFF`), `setDeviceOnOff(bool)`, `getAllStates()` (STATE_REQUEST), `ReturnInit` → On, `DestroyInit` → Off + STATE_REQUEST + czekanie na `highZenabled` (max `BT_AUDIO_OFF_HIGHZ_WAIT_MS`, przy Off lokalnie `highZdisabled`, żeby nie przejść na starym stanie).
- **B1a:** obiekt BT `static` w `taskFunctionsStaticHandlersInit()` (po `pMotor`, PRZED taskami), wskaźnik `pBtAudio` (`tasksFunctions/tasksFunctionsBtAudio.{h,cpp}`); kolejka `i2cQueue4DynamicData` w `bt_audio_sink` (`BT_AUDIO_PARSER_QUEUE_LEN` 10, `hwConfigFile.h`) + `QueueSendDataToBtAudioQueue()` (bez czekania; pdFALSE – pData zwalnia wywołujący), `QueueReceiveFormI2cParsingTask()`, `QueueDeleteDataFormI2cParsingTask()`; task `btAudioReceivedDataParser(bt_audio_sink*)` (stos 4 KB, prio +1 – do zmierzenia); parser I2C `case I2C_COMMAND_GROUP_BTAUDIO` → kolejka BT (pełna – log + zwolnienie pData). `app_main`: BEZ auto-On i BEZ `waitForUp()` – po starcie BT Off, piny high-Z.
- **B1b:** `BT_SUBCOMMAND_CMD_DEVICE_ON_OFF 0x10` (`btAudioDeviceOn_Off`), `_CMD_AUDIO 0x11` (`bt_AudioCommand` → `btAudio*`), `_CMD_STATE_REQUEST 0x12` (4 ramki stanu naraz – decyzja użytkownika: wszystkie naraz, bez osobnych żądań) – `comunicationProtocol.h` (wspólny; STM32 build OK). Task BT: `switch` po podkomendzie, On/Off – `switch ((uint8_t)...)` (bez rzutowania `-Wswitch-bool`) + `default` (uszkodzona ramka).
- **B1c:** `bt_audio_sink::QueueSendDeviceOffRequest()` – „fałszywa” komenda Off (ta sama ramka co ze STM32) do kolejki BT; wołana w `stm32Link::setDown()` (raz na przejście UP → DOWN – `if (isUp())`) i w `radioPowerOff()`, zawsze PO high-Z; `pBtAudio == nullptr` sprawdzane (obiekt łącza powstaje wcześniej).
- **Test sprzętowy 2026-12-15:** wstrzyknięcie przez gdb (podmiana KEEPALIVE w parserze ESP32: `commandGroup`, podkomenda, dane; w `i2cFrame_system` podkomenda pod offsetem 4 – bajt wyrównania po nagłówku, w `i2cFrame_btAudio` pod offsetem 3; skrypt `bt_inject.py` w scratchpadzie sesji) → On działa (STM32 dostaje migawkę). Telefon połączony, muzyka gra → halt STM32 → po 5 s `link DOWN`, high-Z, `DEVICE_ON_OFF 0`, telefon rozłączony w ~0,4 s, **ponowne połączenie z telefonu niemożliwe** (potwierdził użytkownik) → resume STM32 → UP po ~6 s, BT zostaje Off ✅.
- **BT Off po restarcie STM32 (2026-12-15):** `stm32Link::handleSync()` – zmiana boot ID STM32 → `setDown("STM32 restarted (bootId changed)")` (zamiast samego logu): high-Z + zlecenie Off; przy szybkim restarcie STM32 (< 5 s) łącze było jeszcze UP, więc B1c nie zadziałałby. Kasowanie bitu UP → kod niżej w `handleSync` (`syncAckPending`) prowadzi nową sesję jak przy pierwszym starcie. Test: telefon gra → `STM32_Programmer_CLI -rst` → po ~0,6 s SYNC z nowym boot ID → DOWN, high-Z, `DEVICE_ON_OFF 0`, telefon rozłączony (potwierdził użytkownik), UP po ~0,25 s; STM32 dostał stan OFF już po UP ✅. STM32 po restarcie wszedł w `Bluetooth ReturnInit` (BT zapamiętanym źródłem) – po B2 BT włączy się z powrotem na polecenie STM32.
- Nie sprawdzone: `_CMD_AUDIO`, `_CMD_STATE_REQUEST`, Off przy `radioPowerOff()`, zapas stosu taska BT.
- Do sprawdzenia: `E BT_AV: esp_a2d_source_connect:259`, `Invalid AVRC event: 8`, `Unsupported AVRC event: 6` przy każdym On / Off (logi biblioteki).
- `app_main.cpp` – pozostałości po `waitForUp()` (blok `#error ... panic`, komentarz „S5 … waitForUp() niżej”, include `i2c_link_stm32.h`) – czekają na decyzję użytkownika.
- IDE: czerwony znacznik przy `#include "bt_audio/bt_audio.h"` = fałszywy alarm clangd (`constructor_redeclared` w `arduino-audio-tools` `Int24_3bytes_t.h` / `Int24_4bytes_t.h`: dla clang `int32_t` = `int`, dla GCC ESP32 = `long`, `USE_INT24_FROM_INT` z `PlatformConfig/esp32.h`); GCC kompiluje poprawnie.

### STM32 – odbiór ramek stanu BT z ESP32 (2026-11-23)
- Stan BT w `radioStruct.audioDevices.bluetooth` (`btAudioState`), pisze WYŁĄCZNIE `btAudioDevice` (`device_btAudio.{h,cpp}`, `processReceivedData()` – `switch` po `BT_SUBCOMMAND_STATE_*`).
- **Konwencja:** `is...()` = od razu ostatni stan z lokalnej struktury; `get...()` = (4.3) tylko żądanie do ESP32.
- Parser: `case I2C_COMMAND_GROUP_BTAUDIO` → `parserFunction::btAudioToBtAudioDevice()` – przetwarzanie w locie, tylko zapis stanu i log; reakcje – w menu (4.4).

### ESP32 – Bluetooth `bt_audio_sink` (2026-11-21/22, `bt_audio.{h,cpp}`)
- `btConnectionState` (prywatna) – cały stan BT; callbacki biblioteki = prywatne metody statyczne (`static bt_audio_sink* instance`), tylko zapis do struktury + metoda wysyłająca.
- Publiczne `sendToMasterDeviceOnOffState()`, `...ConnectionState()`, `...AVRCPlayStatus()`, `...I2sPinsState()` (ramki zerowane `= {}`); `setI2sPinsState()` – jedyne miejsce zmiany stanu pinów.
- On/Off: sink i I2S tworzone RAZ, potem `start()` / `end(false)`; guardy podwójnego On/Off.
  **Off:** `end(false)` → `esp_bt_gap_set_scan_mode(NON_CONNECTABLE, NON_DISCOVERABLE)` → brakujące DISCONNECTED / STOPPED → zerowanie sesji → `i2sNotConfigured` → **high-Z** → `highZenabled` → **OFF** (high-Z ZAWSZE przed OFF – wspólna szyna I2S do DAC).
  **On:** high-Z off → `i2sNotConfigured` → `begin(cfg)` → `i2sConfigured` → `start()` → ON → migawka. Konstruktor: high-Z jako PIERWSZE, potem `btAudioDeviceOff()`.
- Auto-reconnect tylko podczas On (`BluetoothA2DPSinkExt` przywraca adres przed `start()`); guardy komend AVRC przy BT wyłączonym.
- Protokół: `i2sPinStates : uint8_t` + `static_assert`; `BT_SUBCOMMAND_STATE_DEVICE_ON_OFF 0x00`, `_CONNECTION 0x01`, `_AVRC_PLAY_STATUS 0x02`, `_I2S_PINS 0x03`. HFP wyłączony w `sdkconfig`, GAP musi zostać.
