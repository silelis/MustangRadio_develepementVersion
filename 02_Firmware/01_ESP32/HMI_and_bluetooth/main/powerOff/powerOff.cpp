#include "powerOff.h"
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "StepperOptoPowerOFF/StepperOptoPowerOFF.h"	// pMotor->radioPowerOff() - MCP23008 GP1
#include "bt_audio/bt_audio.h"	// bt_audio_sink::i2sHighImpedanceEnabled() - high-Z pinów I2S przed wyłączeniem
#include "tasksFunctions/tasksFunctionsBtAudio.h"	// pBtAudio - zlecenie BT Off przed wyłączeniem

extern StepperOptoPowerOFF *pMotor;	// tasksFunctionsStepperMotor.cpp

/*---------------------------------------------------------------
 * Lokalny power off ESP32 (bez I2C do STM32).
 * 1. Log z przyczyną.
 * 2. High-Z pinów I2S PRZED wyłączeniem (S4b1a) - przy zasilaniu z USB
 *    ESP32 i STM32 mogą żyć dalej, STM32 może nadawać inne źródło I2S
 *    (opis klasy bt_audio_sink - HIGH-Z); zaraz potem zlecenie BT Off do taska
 *    BT (przy zasilaniu z USB ESP32 żyje dalej - task BT wykona Off).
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
	bt_audio_sink::i2sHighImpedanceEnabled(I2S_PIN_BCK, I2S_PIN_WS, I2S_PIN_DATA);	// high-Z I2S PRZED wyłączeniem (ochrona wspólnej szyny I2S -> DAC)
	if (pBtAudio != nullptr)
	{
		pBtAudio->QueueSendDeviceOffRequest();	// BT Off w tasku BT (samo high-Z nie wystarcza - biblioteka przejmuje piny)
	}
	vTaskDelay(pdMS_TO_TICKS(50));	// log przed zanikiem zasilania
	esp_err_t result = pMotor->radioPowerOff();	// niepodzielny zapis GP1 (MCP23008::updateOLAT)
	if (result != ESP_OK)
	{
		printf("Power off (ESP32): MCP23008 GP1 write FAILED (0x%x)\n", (unsigned int)result);
	}
	vTaskDelay(pdMS_TO_TICKS(1000));	// zasilanie powinno już zniknąć
	printf("Power off (ESP32): power still on (USB supply?)\n");
}
