#include "powerOff.h"
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "StepperOptoPowerOFF/StepperOptoPowerOFF.h"	// pMotor->radioPowerOff() - MCP23008 GP1

extern StepperOptoPowerOFF *pMotor;	// tasksFunctionsStepperMotor.cpp

/*---------------------------------------------------------------
 * Lokalny power off ESP32 (bez I2C do STM32).
 * 1. Log z przyczyną.
 * 2. todo (S4b1a): high-Z pinów I2S + BT Off PRZED wyłączeniem
 *    (KONTEKST_BLUETOOTH.md, 1.0).
 * 3. MCP23008 GP1 = 1 (pMotor->radioPowerOff, niepodzielny zapis
 *    MCP23008::updateOLAT - krok silnika nie nadpisze GP1) ->
 *    przekaźnik K1 puszcza, radio gaśnie; błąd zapisu I2C - log.
 * 4. Gdy zasilanie nie zniknie (ESP32 zasilany z USB) - log i powrót;
 *    GP1 zostaje = 1, więc radia nie da się włączyć, dopóki ESP32
 *    jest zasilany z USB (jak PA0 po stronie STM32).
 * Wołana ze ścieżki awaryjnej klawiatury
 * (keyboardQueueParameters_isEmergencyResetRequired, tasksFunctions.cpp):
 * długie POWER, gdy klawisza nie da się wysłać do STM32 (łącze DOWN -
 * bramka transportu odrzuca klawisze).
 * todo: przy łączu DOWN NVS ESP32 zapisuje sam ESP32 (bez STM32) - do
 *       ustalenia, co zapisywać.
 * Parameters:
 * const char *reason - przyczyna (do logu)
 * Returns:
 * NONE (przy działającym sprzęcie zasilanie znika wcześniej)
 *---------------------------------------------------------------*/
void radioPowerOff(const char *reason)
{
	printf("Power off (ESP32): %s - MCP23008 GP1 (PS_Sust_ESP32) = 1\n", reason);
	vTaskDelay(pdMS_TO_TICKS(50));	// log przed zanikiem zasilania
	esp_err_t result = pMotor->radioPowerOff();	// niepodzielny zapis GP1 (MCP23008::updateOLAT)
	if (result != ESP_OK)
	{
		printf("Power off (ESP32): MCP23008 GP1 write FAILED (0x%x)\n", (unsigned int)result);
	}
	vTaskDelay(pdMS_TO_TICKS(1000));	// zasilanie powinno już zniknąć
	printf("Power off (ESP32): power still on (USB supply?)\n");
}
