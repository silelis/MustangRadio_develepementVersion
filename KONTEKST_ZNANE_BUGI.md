# KONTEKST: Mustang Radio – ZNANE BUGI

> **Dla Claude:** lista znanych, świadomie niepoprawionych błędów (objaw, przyczyna, dlaczego nie poprawione, możliwe rozwiązanie). Zasady pracy: `KONTEKST_I2C.md`, sekcja 0. Przy poprawieniu błędu – przenieść wpis do historii gita (usunąć stąd).
> **Każdy wpis musi mieć** (wymaganie użytkownika 2026-12-29): objaw; **miejsce w kodzie** – układ (STM32 / ESP32), pełna ścieżka pliku, klasa i metoda, konkretny warunek / zmienna; przebieg krok po kroku; przyczynę; dlaczego nie poprawione; **jak naprawić** (co i w której metodzie zmienić); jak wymusić i sprawdzić. Szukać po nazwach metod i warunkach, nie po numerach linii (przesuwają się).
> Skróty ścieżek: **STM** = `02_Firmware/02_STM32/Radio_main/Core/`, **ESP** = `02_Firmware/01_ESP32/HMI_and_bluetooth/main/`.
> Stan na **2026-12-29**.

---

## BT-1: BUT3 (play / pause) po szybkim wznowieniu grania NA TELEFONIE

- **Objaw:** pauza na telefonie, wznowienie na telefonie szybciej niż ~2–4 s → pierwsze BUT3 nie pauzuje (ESP32 wysyła play), dopiero drugie BUT3 pauzuje.
- **Miejsce w kodzie (ESP32, `ESP/bt_audio/bt_audio.cpp` i `.h`, klasa `bt_audio_sink`):**
  - `btAudioPlayPauseToggle()` – decyzja: `playPauseTogglePlaying` true → `pause()`, false → `play()`. Tu widać skutek.
  - `onAudioStateCallback()` – jedyne miejsce, w którym telefon ustawia `playPauseTogglePlaying = true` (strumień `STARTED`). **Tu brakuje informacji o szybkim wznowieniu.**
  - `onAVRCPlayStatusCallback()` – `PAUSED` / `STOPPED` ustawiają false; `PLAYING` celowo nic nie zmienia.
  - `onPlayPosCallback()` – co 1 s zapisuje `btConnectionState.playPosMs`; na razie nikt z tego nie korzysta.
  - STM32 tylko wysyła komendę: `STM/Src/SileliS_code/menu_radioMenu_audio_bluetooth.cpp`, BUT3 krótko → `PlayPauseToggle`. Tam nic nie zmieniać.
- **Przebieg:** gra (true) → pauza na telefonie: AVRC PAUSED → false → wznowienie po ok. 1 s: strumień jeszcze nie stanął, więc nie ma nowego `STARTED` i zostaje false → BUT3 wysyła `play` do grającego telefonu (nic się nie dzieje) i ustawia true → drugie BUT3 pauzuje.
- **Przyczyna:** AVRC (standard) nie ma komendy toggle – przełącznik musi być po stronie radia. ESP32 decyduje wg własnego stanu: „pauza” ustawiają AVRC PAUSED / STOPPED, strumień SUSPEND, rozłączenie; „gra” – TYLKO start strumienia A2DP (STARTED). Po pauzie telefon wysyła strumień jeszcze 2–4 s, więc szybkie wznowienie nie daje nowego STARTED.
- **Dlaczego nie z AVRC PLAYING:** telefon wysyła FAŁSZYWE PLAYING 0,6–0,9 s po każdej pauzie (muzyka stoi) – nieodróżnialne od prawdziwego wznowienia. Filtr czasowy (PLAYING > 1,2 s po PAUSED = prawdziwe) – zrobiony i **odrzucony przez użytkownika** (2026-12-16).
- **Możliwe rozwiązanie:** sygnał „gra” z pozycji utworu (`onPlayPosCallback`, co 1 s – pozycja rośnie tylko przy graniu); najpierw sprawdzić, czy telefon wysyła pozycję także w pauzie. Zmiana w `onPlayPosCallback()`: gdy `play_pos` jest większe od poprzedniego `playPosMs` (porównać przed zapisem) → `playPauseTogglePlaying = true`. Uważać na pozycję wysłaną tuż po pauzie i na zmianę utworu.
- **Jak sprawdzić:** telefon gra przez BT; pauza i wznowienie na telefonie w ciągu ok. 1 s; BUT3 raz. W logu ESP32 powinno być `PlayPauseToggle -> pause`, dziś jest `-> play`. Powtórzyć ze wznowieniem po 5 s i z samą pauzą.

---

## MP3-1: plik, w którym w środku zmienia się częstotliwość próbkowania

- **Objaw:** gra tylko część pliku z częstotliwością pierwszej ramki; reszta jest pomijana, bez logu.
- **Miejsce w kodzie (STM32, `STM/Src/SileliS_code/device_audioFilesPlayer.cpp`, klasa `audioFilesPlayer`):**
  - `decodeFile()` – warunek `if (frame.sampleRate != now.sampleRate) { continue; }` zaraz po bloku `if (now.frameCount == 0)`. **Tu ramka jest wyrzucana.**
  - `prepareI2s()` – ustawia zegar I2S i `nowPlaying.sampleRate`; wołana tylko przy pierwszej ramce i po skoku (`seekFile()`).
- **Przebieg:** pierwsza ramka 44,1 kHz → `prepareI2s(44100)` → dalej ramki 48 kHz: dekodowane, ale każda pomijana przez `continue` → cisza (underruny) aż do ramek 44,1 kHz albo końca pliku.
- **Przyczyna:** zegar I2S jest ustawiany raz, z pierwszej ramki pliku. Ramka z inną częstotliwością zagrana na starym zegarze miałaby złą wysokość dźwięku, dlatego jest pomijana.
- **Dlaczego nie poprawione:** bardzo rzadkie pliki (np. sklejone z dwóch nagrań); decyzja użytkownika 2026-12-29.
- **Jak naprawić:** w `decodeFile()` zamiast `continue` zawołać `prepareI2s(frame.sampleRate)` (przy `false` → `return PLAY_FILE_FAILED`) i potem zapisać tę ramkę normalnie. `prepareI2s()` przy innej częstotliwości sama dogrywa stary dźwięk, zatrzymuje DMA i przestawia zegar. Po niej poprawić `underrunsAtStart` tak jak po `seekFile()`. Uwaga: `playedSamples` / `sampleRate` (czas utworu, próg BUT2 w `changeFile()`) i średni bitrate liczą wtedy próbki dwóch częstotliwości – czas będzie niedokładny. Fałszywa ramka po skoku mogłaby przestawić zegar bez potrzeby: wymagać np. dwóch kolejnych ramek z nową częstotliwością.
- **Jak sprawdzić:** skleić dwa pliki MP3 44,1 i 48 kHz (`copy /b a.mp3+b.mp3 c.mp3`), zagrać: obie części mają być słyszalne z właściwą wysokością, `end, frames` = suma ramek.

---

## MP3-2: zły licznik czasu po wielu FF w pliku VBR z dużą okładką

- **Objaw:** po wielu FF, a potem FR do początku licznik czasu pokazuje za dużo, a przy kolejnych FR może być krótka cisza. Utwór gra dalej od początku.
- **Miejsce w kodzie (STM32, `STM/Src/SileliS_code/device_audioFilesPlayer.cpp`, klasa `audioFilesPlayer`):**
  - `decodeFile()`, `case COMMAND_FREWIND` – warunek `isFileStart = (now.playedSamples <= stepSamples) || (fileData.filePosition <= stepBytes)`. **Tu jest błąd:** porównuje z bajtem 0, a nie z początkiem dźwięku za znacznikiem ID3.
  - `decodeFile()`, `case COMMAND_FFORWARD` – `newPosition` ze średniego bitrate i `playedSamples + stepSamples`; w VBR te dwie wartości się rozjeżdżają.
  - `playFile()` → `skipId3Tag()` – po nim `fileData.filePosition` jest początkiem dźwięku, ale nikt go nie zapamiętuje.
- **Przebieg:** VBR, okładka np. 500 kB → kilka FF: licznik czasu wyprzedza miejsce w pliku → FR do początku: `playedSamples` wciąż duże i `filePosition` > `stepBytes`, więc `isFileStart` = false → skok do środka okładki → dekoder przeskakuje obrazek (krótka cisza) i gra od początku dźwięku, a licznik pokazuje np. 34 s.
- **Przyczyna:** brak zapamiętanego początku dźwięku. Błąd starszy niż poprawki z 2026-12-29; znaleziony w próbie na PC, nie na radiu.
- **Dlaczego nie poprawione:** mały skutek (zły czas, krótka cisza).
- **Jak naprawić:** nowa zmienna z początkiem dźwięku: `const uint64_t audioStart = fileData.filePosition` w `playFile()` zaraz po `skipId3Tag()`, przed `resumeFile()` (po wznowieniu `filePosition` jest już w środku utworu), przekazana do `decodeFile()`. W `COMMAND_FREWIND`: `isFileStart` także gdy `filePosition <= audioStart + stepBytes`; wtedy `seekFile(pDecoder, audioStart)` zamiast `seekFile(0)` + `skipId3Tag()`, a `playedSamples = 0`. Nie trzymać w `fileData_t`: `startFileReading()` ją zeruje.
- **Jak sprawdzić:** plik VBR z okładką ok. 500 kB (na karcie testowej nie ma: `skala_vbr.mp3` jest bez okładki, `skala_okladka.mp3` to CBR – dograć okładkę do kopii `skala_vbr.mp3`); 10 × FF, potem FR do początku: `playedSamples` ma wrócić do ok. 0.

---

## Obserwacja bez ustalonej przyczyny: jednorazowy reset STM32 (2026-12-29, ok. 18:02)

- **Objaw:** STM32 sam się zresetował w trakcie testów z udawanym wyjęciem karty; mniej więcej wtedy z Windowsa zniknął też COM5 (ST-LINK). Później się nie powtórzyło.
- **Miejsce w kodzie:** nieznane. Podejrzenie: kabel / port USB albo zasilanie; bez dowodu.
- **Co zrobić przy powtórce:** nie wgrywać i nie resetować; odczytać `RCC_RSR` (0x58024530, znaczenie bitów: RM0455) przez CubeProgrammer w trybie HOTPLUG, potem skasować flagi bitem RMVF (0x00010000) i zapisać 0. Sprawdzić, czy w logu COM5 przed resetem jest `assert` albo HardFault.
