# KONTEKST: Mustang Radio – wątek BLUETOOTH (sterowanie BT ze STM32, dioda statusu led3)

> **Dla Claude:** przeczytaj ten plik ORAZ `KONTEKST_I2C.md` (zasady pracy – sekcja 0, środowisko i testy – sekcja 1, łącze – sekcja 2). Przed commitem w wątku BT aktualizuj TEN plik.
> Stan na **2026-12-16**: gałąź `poprawki-bt` (z `main`). Zrobione: BTstack usunięty, task BT na ESP32 + komendy STM32 → ESP32, klasa `esp32BtControl` na STM32, led3 (także przy starcie na BT).
> Plik odchudzony 2026-12-15 – szczegóły zamkniętych kroków i testów: historia gita, np. `git show 556f922e:KONTEKST_BLUETOOTH.md`.

---

## 1. DO ZROBIENIA / OTWARTE (kolejność wg ustaleń)

- **BT wyłączanie (sprawdzone 2026-12-16):** VOL przy grającym telefonie → Off: DISCONNECTING → DISCONNECTED w ~0,2 s, high-Z po 440–560 ms (limit STM32 3000 ms), telefon nie gra dalej, brak trzasku – 5 prób OK. Biblioteka w `end()` zeruje `last_connection` PRZED `disconnect()` (`esp_a2d_disconnect(00:00…)`), mimo to rozłączenie działa. Wcześniej obserwowany błąd nie powtórzył się – przy powtórce: logger obu portów, zapisać czas. Ewentualnie później: pauza AVRC przed rozłączeniem (diff przygotowany 2026-12-16, nie wprowadzony).
- **Radio NIE łączy się samo z telefonem (decyzja użytkownika 2026-12-16):** przełącznik `BLUETOOTH_AUTO_RECONNECTION_WITH_MOBILE` w `bt_audio.h` (0; stary kod auto-reconnect pod `#if`). Przyczyna błędu „telefon nie może się połączyć po dłuższym czasie”: przy `set_auto_reconnect(true)` biblioteka po zerwaniu łącza ponawia łączenie do 1000 razy (`AUTOCONNECT_TRY_NUM`, `BluetoothA2DPSink.cpp:740`) – ESP32 sam pagingował telefon, połączenie z telefonu dostawało błąd; pełne koło VOL (`end()`) przerywało pętlę. Błąd `esp_a2d_source_connect:259` przy On: wyścig w bibliotece – `reconnect()` zaraz po asynchronicznym `esp_a2d_sink_init()` (flaga IDF `g_a2dp_on_deinit` jeszcze true); przy 0 bez znaczenia. Test: 15 min BT On bez telefonu → ręczne połączenie z telefonu OK.
- **S3 – klawisze BT (zrobione 2026-12-16, test na sprzęcie OK):** BUT3 short = `PlayPauseToggle` (o play / pause decyduje ESP32 – własny stan `playPauseTogglePlaying`, AVRC nie ma toggle), BUT4 short next, BUT4 long FF, BUT2 short previous, BUT2 long rewind (long press co 750 ms = jedna komenda przewijania). Zabezpieczenie TYLKO w STM32 (decyzja użytkownika – jeden MCU chroni): `esp32BtControl::setAudioCommand()` nie wysyła przy telefonie niepołączonym (log „NOT sent”). Znany błąd przełącznika: `KONTEKST_ZNANE_BUGI.md` (BT-1). Do commita.
- Reakcje na błędy BT (nieudane połączenie, `ESP_AVRC_PLAYBACK_ERROR`, rozłączenie w trakcie grania) – **zamknięte (decyzja użytkownika 2026-12-16): wystarczy led3** (miga / świeci wg połączenia).
- Sprawdzone 2026-12-16: **power off przy grającym BT** (przycisk POWER, ścieżka STM32): Off → DISCONNECTED po 0,2 s → high-Z → STM32 high-Z wait 440 ms → PA0 High. Stos taska BT: ~2 KB wolne z 4 KB. Nie sprawdzone (pominięte): komenda audio Stop (brak klawisza), ścieżka power off ESP32 (`powerOff.cpp` – high-Z przed Off; wymaga długiego DOWN łącza).
- Logi biblioteki przy On / Off `Invalid AVRC event: 8`, `Unsupported AVRC event: 6` – **nieistotne (decyzja użytkownika 2026-12-16)**: biblioteka zgłasza nieobsługiwane zdarzenia AVRC, bez wpływu na działanie.
- led3 dla pozostałych urządzeń (ciała `<Urządzenie>_Led3Refresh` puste): AM/FM/DAB – „Active antena”, SD/USB – „Media In” – ten sam wzorzec co BT.
- Opcjonalnie: metadane, głośność, pozycja – nowe podkomendy stanu, jeśli STM32 potrzebuje. Lepsze kodeki – dopiero ESP-IDF ≥ 6.1 + ESP32-A2DP ≥ 1.8.12 (dziś tylko SBC; kodeki zgłaszać po udanej próbnej inicjalizacji przy każdym starcie, bez NVS).

---

## 2. Zasady BT (ustalenia użytkownika – muszą zostać)

- **BT gra tylko na polecenie STM32.** ESP32 po starcie: obiekt BT jest, BT Off, piny I2S high-Z. Włącza STM32 (`radioMenuAudioBluetooth_ReturnInit` → On), wyłącza STM32 (`_DestroyInit` → Off + czekanie na high-Z przed następnym źródłem).
- **Wspólna szyna I2S → DAC:** dwa nadajniki = uszkodzenie. **High-Z pinów I2S ZAWSZE przed Off** oraz od razu przy: utracie łącza (`stm32Link::setDown()`), restarcie STM32 (nowy boot ID), lokalnym power off ESP32 (`powerOff.cpp`, przed GP1). Potem BT Off przez kolejkę taska BT (`QueueSendDeviceOffRequest()` – „fałszywa” komenda Off; nie w taskach timerów / parsera).
- **Biblioteka przy starcie strumienia sama konfiguruje I2S** (z pominięciem `setI2sPinsState()`) – samo high-Z chroni szynę tylko przy BT Off.
- **High-Z odporne na aktualizację biblioteki:** całe sterowanie pinami w naszej klasie (`bt_audio_sink`, `BluetoothA2DPSinkExt : BluetoothA2DPSink`), **bez zmian w `Components/ESP32-A2DP`**; jedyne miejsce zmiany stanu pinów: `setI2sPinsState()`. Przy zmianie IDF / biblioteki – sprawdzić wszystkie przypadki high-Z na sprzęcie.
- Callbacki biblioteki – tylko zapis do `btConnectionState` + wysyłka stanu; nic blokującego.
- Ramka BT: `= {}`, nagłówek `seti2cFrame_btAudioHeaderData()`, `pData` `char[]` z `new (std::nothrow)`. Kolejka TX ESP32 – 20 ramek, czekanie max 10 ms – nie zasypywać seriami.
- STM32: parser przetwarza ramki BT w locie (tylko zapis stanu, log, klawisz wirtualny); reakcje w menu. `is...()` = ostatni stan z lokalnej struktury; `get...()` = tylko żądanie do ESP32.
- **Dioda statusu led3** pokazuje stan TYLKO bieżącego urządzenia. W DOWN łącza led3 = karuzela ESP32.

---

## 3. Jak działa (fakty potrzebne dalej)

**Protokół (`comunicationProtocol.h`, grupa `I2C_COMMAND_GROUP_BTAUDIO` 0x05, ramka `i2cFrame_btAudio` 5 B):**
- Stan ESP32 → STM32: `BT_SUBCOMMAND_STATE_DEVICE_ON_OFF 0x00`, `_CONNECTION 0x01`, `_AVRC_PLAY_STATUS 0x02`, `_I2S_PINS 0x03` (`i2sPinStates : uint8_t`).
- Komendy STM32 → ESP32: `BT_SUBCOMMAND_CMD_DEVICE_ON_OFF 0x10`, `_CMD_AUDIO 0x11` (`bt_AudioCommand`), `_CMD_STATE_REQUEST 0x12` (odpowiedź: 4 ramki stanu naraz).

**ESP32:**
- `bt_audio_sink` (`main/bt_audio/bt_audio.{h,cpp}`): stan w `btConnectionState`; `sendToMaster*()` (przy łączu DOWN / pełnej kolejce – log, bez `assert`). Sink i I2S tworzone raz, potem `start()` / `end(false)`; guardy podwójnego On / Off. **Off:** `end(false)` → `esp_bt_gap_set_scan_mode(NON_CONNECTABLE, NON_DISCOVERABLE)` → brakujące DISCONNECTED / STOPPED → zerowanie sesji → high-Z → OFF. **On:** high-Z off → `begin(cfg)` → `start()` → ON → migawka stanu. Auto-reconnect tylko podczas On. HFP wyłączony, GAP musi zostać. Stos BT: tylko ESP32-A2DP + Bluedroid (BTstack usunięty).
- Obiekt `static` w `taskFunctionsStaticHandlersInit()`, wskaźnik `pBtAudio` (`tasksFunctionsBtAudio.{h,cpp}`); kolejka w obiekcie (`BT_AUDIO_PARSER_QUEUE_LEN` 10); task `btAudioReceivedDataParser` (prio +1) wykonuje komendy. Parser I2C: `case I2C_COMMAND_GROUP_BTAUDIO` → walidacja długości → kolejka BT (pełna – log; `pData` zwalnia kolejka).

**STM32:**
- Klasa `esp32BtControl` (`device_audio_esp32bluetooth.{h,cpp}`): część statyczna – parser `processReceivedData()` (zapis do `radioStruct.audioDevices.bluetooth`); obiekt `new` w `radioMenuAudioBluetooth_Init`, `delete` w `_DestroyInit` (`pEsp32BtControl`). `ReturnInit`: On + `getAllStates()`. `DestroyInit`: Off + żądanie stanu + czekanie na `isI2sPinsState_HIGH_Z` (co `BT_AUDIO_OFF_HIGHZ_POLL_MS` 20, max `BT_AUDIO_OFF_HIGHZ_WAIT_MS` 3000).
- Przy zmianie urządzenia: `bindKeyboardToFunction::buildExecutableButtonsArrayEmpty()` czyści klawisze urządzeń [7..25] (globalne i wirtualne zostają); urządzenie wiąże swoje klawisze w `ReturnInit`. Wejście w peryferia – bez czyszczenia.

**led3 (STM32):**
- Klawisze wirtualne: `ESP32_LINK_RESTORED_VIRTUAL_KEYBOARD` 0x01, `ESP32_LINK_LOST_POWER_OFF_VIRTUAL_KEYBOARD` 0x02 (globalne), **`LED3REFRESH_VIRTUAL_KEYBOARD` 0x03** (klawisz urządzenia, w czyszczonej części tablicy).
- Każde urządzenie audio (7) i peryferium (11) ma `radioMenu<Urządzenie>_Led3Refresh(void *context)`, wiązaną w swoim `ReturnInit`; task menu wykonuje funkcję BIEŻĄCEGO urządzenia.
- Aktywacja: `parserFunction::led3RefreshToRadioMenu()` – na końcu KAŻDEGO `ReturnInit` (decyzja: nie wołać funkcji led3 bezpośrednio) oraz z parsera BT przy zmianie połączony ↔ niepołączony i przy `device on/off` 0 → 1 (zabezpieczenie przed zgubioną ramką LED).
- Kolory (`device_ledsController.h`): `MEDIA_NOT_CONNECTED` (miga czerwony / zielony), `MEDIA_CONNECTED` (zielony ciągły); użycie: `setLedErrorBlinking(...)` + `sendDataToI2cTransmitQueueLeds()`. Bez wrappera / filtra „tylko przy zmianie” (decyzja).
- Brak led3 przy starcie na BT (do 2026-12-15) – przyczyna po stronie I2C ESP32 (gubienie ramek przez `printf` w tasku rx): `KONTEKST_I2C.md`, sekcja 3.

**Inne:**
- IDE: czerwony znacznik przy `#include "bt_audio/bt_audio.h"` = fałszywy alarm clangd (`Int24_*bytes_t.h`: dla clang `int32_t` = `int`, dla GCC ESP32 = `long`); GCC kompiluje poprawnie.

---

## 4. Test na sprzęcie (lista kontrolna)
- Start radia na BT i na innym źródle: led3 (BT: miga czerwony / zielony bez telefonu, zielony z telefonem), brak `NOT to me` / `frame length out of range` / `TIMEOUT` w logach.
- Telefon gra → VOL na inne źródło (Off, high-Z przed następnym źródłem) → powrót do BT (On, reconnect).
- Telefon gra → reset / zatrzymanie STM32 (DOWN, high-Z, Off, telefon rozłączony) → powrót łącza (BT On tylko gdy BT wybrany).
- Reset ESP32 przy BT wybranym na STM32 (UP → ReturnInit → On, led3).
- Test z telefonem i odsłuchem robi użytkownik.
