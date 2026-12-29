# KONTEKST: Mustang Radio – ZNANE BUGI

> **Dla Claude:** lista znanych, świadomie niepoprawionych błędów (objaw, przyczyna, dlaczego nie poprawione, możliwe rozwiązanie). Zasady pracy: `KONTEKST_I2C.md`, sekcja 0. Przy poprawieniu błędu – przenieść wpis do historii gita (usunąć stąd).
> Stan na **2026-12-29**.

---

## BT-1: BUT3 (play / pause) po szybkim wznowieniu grania NA TELEFONIE

- **Objaw:** pauza na telefonie, wznowienie na telefonie szybciej niż ~2–4 s → pierwsze BUT3 nie pauzuje (ESP32 wysyła play), dopiero drugie BUT3 pauzuje.
- **Gdzie:** ESP32 `bt_audio_sink::btAudioPlayPauseToggle()` i `playPauseTogglePlaying` (`main/bt_audio/bt_audio.{h,cpp}`); STM32 wysyła tylko `PlayPauseToggle` (`menu_radioMenu_audio_bluetooth.cpp`).
- **Przyczyna:** AVRC (standard) nie ma komendy toggle – przełącznik musi być po stronie radia. ESP32 decyduje wg własnego stanu: „pauza” ustawiają AVRC PAUSED / STOPPED, strumień SUSPEND, rozłączenie; „gra” – TYLKO start strumienia A2DP (STARTED). Po pauzie telefon wysyła strumień jeszcze 2–4 s, więc szybkie wznowienie nie daje nowego STARTED.
- **Dlaczego nie z AVRC PLAYING:** telefon wysyła FAŁSZYWE PLAYING 0,6–0,9 s po każdej pauzie (muzyka stoi) – nieodróżnialne od prawdziwego wznowienia. Filtr czasowy (PLAYING > 1,2 s po PAUSED = prawdziwe) – zrobiony i **odrzucony przez użytkownika** (2026-12-16).
- **Możliwe rozwiązanie:** sygnał „gra” z pozycji utworu (`onPlayPosCallback`, co 1 s – pozycja rośnie tylko przy graniu); najpierw sprawdzić, czy telefon wysyła pozycję także w pauzie.

---

## MP3-1: plik, w którym w środku zmienia się częstotliwość próbkowania

- **Objaw:** gra tylko część pliku z częstotliwością pierwszej ramki; reszta jest pomijana, bez logu.
- **Gdzie:** STM32 `audioFilesPlayer::decodeFile()` (`device_audioFilesPlayer.cpp`), warunek `frame.sampleRate != now.sampleRate`.
- **Przyczyna:** zegar I2S jest ustawiany raz, z pierwszej ramki pliku.
- **Dlaczego nie poprawione:** bardzo rzadkie pliki (np. sklejone z dwóch nagrań); decyzja użytkownika 2026-12-29.
- **Możliwe rozwiązanie:** przy zmianie zawołać `prepareI2s()` z nową częstotliwością (krótka cisza w miejscu zmiany).

---

## SD-1: karta resetuje się w ostatniej chwili inicjalizacji

- **Objaw:** radio nie reaguje na klawisze do ok. 50 min albo do wyłączenia zasilania.
- **Gdzie:** STM32 HAL `HAL_SD_Init()` (`stm32h7xx_hal_sd.c`), ostatnia pętla `HAL_SD_GetCardState()`, wołane z `sdCardMedia::isMediaPresent()`.
- **Przyczyna:** `SDMMC_DATATIMEOUT` (3000000) jest limitem w taktach dla danych, ale ta pętla porównuje go z milisekundami. Karta musiałaby stracić styk w oknie rzędu dziesiątek µs. Znalezione w przeglądzie kodu, nigdy nie zaobserwowane.
- **Dlaczego nie poprawione:** wymaga własnej `BSP_SD_Init()` zamiast wersji ST, czyli zmiany startu każdej karty.
- **Możliwe rozwiązanie:** `BSP_SD_Init()` w `sd_diskio.c` (USER CODE) z `HAL_SD_InitCard()`, `HAL_SD_ConfigWideBusOperation()` i czekaniem najwyżej `SD_TIMEOUT`.
