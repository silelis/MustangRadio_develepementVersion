# stm32_diag – diagnoza STM32 + FreeRTOS bez resetu

Jedno kliknięcie, a skrypt mówi, gdzie stoi program, czy był wyjątek (HardFault, BusFault…), w którym tasku, jaki zapas stosu ma każdy task, czy jakiś TCB jest uszkodzony i ile zostało sterty FreeRTOS.
Łączy się przez ST-Link w trybie **HOTPLUG**: rdzeń zatrzymuje się na ułamek sekundy i działa dalej. **Nie ma resetu**, więc stan zawieszonego programu zostaje zachowany.

Pliki:
- `stm32_diag.bat` – uruchamia skrypt (dwuklik albo wiersz poleceń), na końcu `pause`;
- `stm32_diag.ps1` – właściwy skrypt (Windows PowerShell 5.1, bez dodatkowych modułów).

## Wymagania
- Windows, **STM32CubeProgrammer** (`C:\Program Files\STMicroelectronics\STM32Cube\STM32CubeProgrammer\bin\STM32_Programmer_CLI.exe` albo w `PATH`);
- **STM32CubeIDE** w `C:\ST\STM32CubeIDE*` (skrypt bierze stamtąd `arm-none-eabi-nm` i `arm-none-eabi-addr2line`);
- ST-Link podłączony, **sesja debug w CubeIDE rozłączona** (sonda zajęta = błąd połączenia);
- **plik ELF zgodny z wgranym firmware** – inaczej nazwy funkcji i adresy zmiennych będą błędne (skrypt wypisuje datę ELF – porównaj z czasem wgrania).

## Użycie
```
stm32_diag.bat                                   (ELF: najnowszy *.elf w ..\Debug)
stm32_diag.bat -Elf D:\projekt\Debug\app.elf     (wskazany ELF)
stm32_diag.bat -Samples 5                        (liczba próbek PC, domyślnie 3)
```
Raport jest też zapisywany do `%TEMP%\stm32_diag_last.txt` (do wklejenia / porównania).

## Jak czytać wynik
| Sekcja | Znaczenie |
|---|---|
| `probka N: PC=… funkcja (plik:linia)` | gdzie był rdzeń w chwili próbki, `LR` – skąd ją wywołano |
| `>>> PROGRAM STOI` | wszystkie próbki w tej samej funkcji i linii (pętla `for(;;)` przy `-O0` to 2 instrukcje – PC może się różnić o 2 B) **i** przerwania wyłączone (PRIMASK / BASEPRI / FAULTMASK) albo rdzeń w wyjątku: pętla `configASSERT` (`taskDISABLE_INTERRUPTS(); for(;;)`), hook przepełnienia stosu (`stackOverflowHandler`), HardFault – funkcja i linia z próbki mówią, która |
| `>>> PC ... w tej samej linii, przerwania wlaczone` | zwykle bezczynność (task IDLE) – uruchom z `-Samples 10`; jeśli dalej ta sama linia – pętla aktywna (np. czekanie na flagę) |
| `Wyjatek (IPSR=…)` | 0 = zwykły kod taska; 3 = HardFault, 4/5/6 = MemManage / BusFault / UsageFault; >= 16 – przerwanie |
| `SCB: CFSR / HFSR / MMFAR / BFAR` + opis bitów | przyczyna wyjątku (np. `PRECISERR` + `BFARVALID` → zły adres w `BFAR`; `INVSTATE` → skok przez zły wskaźnik funkcji; `STKERR` → przepełnienie stosu przy wejściu w wyjątek) |
| `Instrukcja z bledem (PC ze stosu wyjatku)` | przy wyjątku: dokładna instrukcja, która go spowodowała, i funkcja, która ją wywołała |
| `Biezacy task` | task wykonywany w chwili zatrzymania (`pxCurrentTCB`) |
| Tabela tasków | `Stan` (Ready / Blocked(czas) / Blocked/Susp – czekanie bez limitu lub zawieszony / Usuwany), `Prio`, `StosB` – rozmiar stosu (tylko stosy ze sterty FreeRTOS; `?` = stos statyczny, np. IDLE, Tmr Svc), `WolneB` – **najmniejszy zapas stosu od startu** (bajty wzorca 0xA5 od dna stosu) |
| `!!! TCB USZKODZONY` | pola TCB nadpisane – zwykle przepełnienie stosu taska / bufora leżącego **wyżej w pamięci** (stos rośnie w dół i wchodzi w poprzedni blok sterty); znaleźć watchpointem na uszkodzonym polu |
| `!!! STOS PRZEPELNIONY` / `! maly zapas stosu` | `WolneB` = 0 / < 128 B – zwiększyć stos taska |
| `Sterta FreeRTOS` | wolne teraz / minimum od startu (`heap_4`) |

Przykład (2026-12-21, Mustang Radio): program stał na `configASSERT(pxUnblockedTCB)` w `xTaskRemoveFromEventList`; TCB taska `initTasks` był wyzerowany przez przepełniony stos `defaultTask` (128 słów, `MX_USB_HOST_Init()` potrzebuje 164). Poprawka: stos 256 słów w CubeMX.

## Użycie w innym projekcie
1. Skopiuj katalog `debugger_tools` (oba pliki) do katalogu projektu CubeIDE – obok katalogu `Debug` (wtedy ELF znajdzie się sam); w innym układzie podawaj `-Elf`.
2. Projekt musi spełniać (sprawdź, jeśli tabela tasków wygląda dziwnie):
   - **FreeRTOS** z symbolami: `pxCurrentTCB`, `pxReadyTasksLists`, `xDelayedTaskList1/2`, `xPendingReadyList`, `xSuspendedTaskList` (`INCLUDE_vTaskSuspend 1`), `xTasksWaitingTermination` (`INCLUDE_vTaskDelete 1`), `ucHeap`; skrypt przerywa z komunikatem „W ELF brak symbolu …”, gdy któregoś brakuje;
   - liczba priorytetów i rozmiar sterty są liczone z ELF (rozmiary symboli `pxReadyTasksLists`, `ucHeap`) – nic nie trzeba wpisywać;
   - **układ TCB** jak w standardowym porcie Cortex-M (nazwa taska pod TCB+0x34, `pxStack` pod TCB+0x30): bez `portUSING_MPU_WRAPPERS`, bez `configUSE_LIST_DATA_INTEGRITY_CHECK_BYTES`, `configMAX_TASK_NAME_LEN` dowolne (czytane max. 16 znaków). Inna konfiguracja → poprawić offsety w funkcji odczytu tasków w `.ps1` (sprawdzić w gdb: `p &((TCB_t*)0)->pcTaskName`);
   - **`configCHECK_FOR_STACK_OVERFLOW` 2** (albo `tskSET_NEW_STACKS_TO_KNOWN_VALUE`) – wypełnia stosy wzorcem 0xA5; bez tego kolumna `WolneB` nie ma sensu;
   - `heap_4` (lub `heap_2/5`) – dla kolumny `StosB` i linii o stercie (`xFreeBytesRemaining`); przy innym `heap_x` te pola mogą być `?` / pominięte;
   - zmienne FreeRTOS w zakresie RAM `_sdata` … `_ebss` (standardowy skrypt linkera CubeIDE) – stąd jest zrzut RAM.
3. Inny mikrokontroler STM32 (F4, G4, L4…) – działa tak samo (rejestry SCB są wspólne dla Cortex-M3/M4/M7/M33). Wyjątek: Cortex-M0/M0+ nie ma CFSR / HFSR (sekcja SCB pokaże zera).

## Ograniczenia
- Projekt bez FreeRTOS: skrypt przerwie się po próbkach PC (brak symboli) – próbki i tak powiedzą, gdzie stoi program.
- Jeśli rdzeń jest w resecie / uśpieniu (STOP) albo SWD wyłączone przez program – brak połączenia.
- Do szukania, KTO nadpisuje pamięć: gdb + OpenOCD + watchpoint na uszkodzonym polu (wymaga resetu – `monitor reset halt`, przerwanie po utworzeniu taska, `watch *(uint32_t*)adres`).
