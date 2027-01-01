/*
 * device_powerOff.h
 *
 * Procedura wyłączenia radia po stronie STM32 - JEDNA funkcja
 * radioPowerOff() (ustalenie 2026-12-06: osobny plik na każdym chipie).
 * Sprzęt: PA0 = PS_Sust_STM32 (CubeMX, main.h) -> MCU_PS_SUSTAIN:
 * High = wyłączenie (Q2 otwarty, Q1 zatkany, przekaźnik K1 puszcza),
 * Low / wysoka impedancja = podtrzymanie (R7 trzyma Q2 zatkany).
 * Schemat: 01 Hardware - developement/08 All_togother.
 */
#ifndef INC_SILELIS_CODE_DEVICE_POWEROFF_H_
#define INC_SILELIS_CODE_DEVICE_POWEROFF_H_

class radioMenu;

void radioPowerOff(radioMenu *pMenu, const char *reason);	//procedura power off (opis w .cpp); wołać TYLKO z taska menu
bool isRadioPowerOffInProgress(void);						//true od początku radioPowerOff() - parser odrzuca klawisze z ESP32 i klawisz wirtualny
															//(menu już ich nie obsłuży)

void radioPowerOffDeadlineStart(void);						//C2: zlecono wyłączenie - od teraz menu ma na nie POWER_OFF_DEADLINE_MS
void radioPowerOffDeadlineCheck(void);						//C2: termin minął -> wyłączenie bez menu; woła task i2cLink co 1 s

#endif /* INC_SILELIS_CODE_DEVICE_POWEROFF_H_ */
