#pragma once
/*---------------------------------------------------------------
 * powerOff.h
 *
 * Wyłączenie radia po stronie ESP32 - JEDNA funkcja radioPowerOff()
 * (ustalenie 2026-12-06: osobny plik na każdym chipie).
 * Sprzęt: MCP23008 GP1 (POWER_SUPPLU_SUSTAIN_MASK) -> PS_Sust_ESP32
 * -> MCU_PS_SUSTAIN: 1 = wyłączenie (przekaźnik K1 puszcza).
 * Schemat: 01 Hardware - developement/08 All_togother.
 * Używana, gdy łącze ze STM32 jest DOWN (STM32 nie wykona procedury
 * power off) - przy łączu UP długie POWER idzie do STM32.
 *---------------------------------------------------------------*/

void radioPowerOff(const char *reason);	// lokalny power off ESP32 (opis w .cpp)
