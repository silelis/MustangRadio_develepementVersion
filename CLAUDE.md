# Mustang Radio – główny kontekst Claude (konfiguracja)

## Graf kodu – graphify (skan automatyczny)
- Narzędzie: **graphify** (PyPI `graphifyy`, CLI `graphify`; repo Graphify-Labs/graphify). Zainstalowane lokalnie: `py -3.14 -m pip install --user graphifyy` → `%APPDATA%\Python\Python314\Scripts\graphify.exe` (2026-12-09, v0.9.129). UWAGA: graphify.ai to inny produkt (KPI), nie ten.
- **Skan przy każdym starcie sesji Claude:** hook `SessionStart` w `.claude/settings.json` (katalog `.claude/` jest w `.gitignore` – plik tylko lokalnie, na innym komputerze dodać ponownie) uruchamia w tle `graphify update .` w katalogu `02_Firmware` (tylko AST tree-sitter, bez LLM / klucza API, lokalnie; bez zmian w kodzie ~1 s, pełny ~40 s). Gdy graphify nie jest zainstalowany – hook nic nie robi. Log: `02_Firmware/graphify-out/session_update.log`.
- **Zakres:** nasz kod firmware; pominięte (`02_Firmware/.graphifyignore`): `build/`, `Debug/`, `Release/`, `Components/` (biblioteki ESP32), `Drivers/`, `Middlewares/` (HAL, FreeRTOS), `testowe/`, logi.
- **Wyniki (nie w gicie, `.gitignore`):** `02_Firmware/graphify-out/` – `GRAPH_REPORT.md` (podsumowanie: najważniejsze węzły, społeczności), `graph.json`, `graph.html`, `cache/`.
- **Jak korzystać zamiast przeszukiwania plików:** najpierw `GRAPH_REPORT.md`; zapytania (w katalogu `02_Firmware`): `graphify explain "stm32Link"`, `graphify path "A" "B"`. Graf to pomoc w orientacji – przed zmianą kodu i tak czytać właściwy plik.
- Ograniczenia: część nagłówków C/C++ z makrami parsuje się częściowo (ostrzeżenia przy skanie); 4 pliki ESP32 nie są w UTF-8 (`tasksFunctionsLeds.h`, `tasksFunctionsStorage.*`, `tasksFunctionsStepperMotor.h`).

## Konteksty wątków
- `KONTEKST_I2C.md` – łącze STM32 ↔ ESP32 (I2C, synchronizacja, keep-alive, power off), zasady pracy z użytkownikiem; pozostałe wątki (BT zamknięty 2026-12-16 – opis w klasach `bt_audio_sink` / `esp32BtControl`): `KONTEKST_NVS_ZAPISYWANIE_USTAWIEN.md`, `KONTEKST_AUDIO_TDA7419.md`, `Kontekst_FM_AM_DAB_firmware.md`, `KONTEKST_SI468X_POPRAWKI_HW.md`, `KONTEKST_MP3.md` (odtwarzacz plików audio – pomysł), `KONTEKST_ZNANE_BUGI.md` (znane, świadomie niepoprawione błędy), `KONTEKST_LOADER_QSPI.md` (External Loader `.stldr` dla W25Q128 na STM32H7A3 – plan, ustawienia CubeMX).
