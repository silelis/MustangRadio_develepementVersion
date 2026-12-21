@echo off
rem Diagnoza STM32 (FreeRTOS) bez resetu: gdzie stoi program, wyjatek/HardFault, taski, stosy, sterta.
rem Uzycie: stm32_diag.bat [-Elf sciezka\plik.elf] [-Samples 3]
rem Wymaga: ST-Link podlaczony, sesja debug w STM32CubeIDE rozlaczona.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0stm32_diag.ps1" %*
pause
