 /* C++ exception handling example

   This example code is in the Public Domain (or CC0 licensed, at your option.)

   Unless required by applicable law or agreed to in writing, this
   software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
   CONDITIONS OF ANY KIND, either express or implied.
*/

//#include <iostream>
#include "freertos/projdefs.h"
#include "hwConfigFile.h"
#include <inttypes.h>
#include "cstdio"
#include "driver/gpio.h"
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/gptimer.h"
#include "esp_log.h"
#include "keyboard/keyboard.h"
//#include "Leds/Leds_backlight.h"
//#include "StepperOpto/StepperOptoPowerOFF.h"
#include "tasksFunctions/tasksFunctions.h"
#include "tasksFunctions/tasksFunctionsLeds.h"
#include "tasksFunctions/tasksFunctionsStepperMotor.h"
#include "tasksFunctions/tasksFunctionsBtAudio.h"
//#include "NVSeeprom/NVSeeprom.h"

#include "i2c_engine/i2c_link_stm32.h"	// p_stm32Link->waitForUp() - start BT dopiero przy łączu UP
#include "bt_audio/bt_audio.h"

#include "driver/uart.h"
#include "common/myPrintfTask/myPrintfTask.h"	// logi przez task printujący (pPrintf->feedPrintf) - klasa wspólna z STM32
void init_uart();



/********************************************************************
* @brief  [Krótki opis funkcji]
*
* [Dłuższy opis funkcji, w którym można wyjaśnić szczegóły działania,
*  algorytmy, przypadki brzegowe itp.]
*
* @param  [parametr1] [Typ parametru] Opis pierwszego parametru.
* @param  [parametr2] [Typ parametru] Opis drugiego parametru.
* @param  [parametr3] [Typ parametru] Opis trzeciego parametru.
*
* @return [Typ zwracanej wartości] Opis tego, co funkcja zwraca.
* @retval [wartość_1] Opis pierwszej możliwej wartości zwracanej.
* @retval [wartość_2] Opis drugiej możliwej wartości zwracanej.
*
* @note   [Dodatkowe informacje, jeśli są istotne]
* @warning [Ostrzeżenia dotyczące używania funkcji, jeśli istnieją]
*******************************************************************/




TaskHandle_t handlerTask_ledDisplay;
TaskHandle_t handlerTask_backlightDisplay;	
TaskHandle_t handlerTask_stepperMotorDataPasrser;	
TaskHandle_t handlerTask_i2cSlaveTransmit; //uchwyt do taska obsługującego transmisję z i2c slave to i2c master
TaskHandle_t handlerTask_i2cSlaveReceive; //uchwyt do taska obsługającego odbieranie danych z i2c slave to i2c master
TaskHandle_t handlerTask_i2cReceivedDataParser; //uchwyt do taska obsługającego parsowanie otrzymanych z i2c danych
TaskHandle_t handlerTask_btAudio;	//uchwyt taska bluetooth

//#include "driver/i2c_slave.h"

extern "C" void app_main(void)
{
	/* CAUTION */
	//this project had been created with:
	//- Visual Studio 2019
	//- VisualGDB-6.0
	//- esp-idf 5.2 ==? 5.2.2
	/* CAUTION */

	bt_audio_sink::i2sHighImpedanceEnabled(I2S_PIN_BCK, I2S_PIN_WS, I2S_PIN_DATA);		//musi być na samym początku, aby nie uszkodzić urządzeń szyny I2S

	QueueHandle_t handlerQueue_MainKeyboard;
	TaskHandle_t handlerTask_keyboardQueueParametersParser;
	
	init_uart();	
	

	const char *main_TAG = "Main function:";
	printf("\n\n\n\n\n\n\n\n\n\n%s starting...\n", main_TAG);
	
	//funkcja inicjalizująca handlery (static, widoczne tylkow headerze) funkcji tasków 
	taskFunctionsStaticHandlersInit();
	
	BaseType_t taskCreated;	//wynik xTaskCreate - operacja zawsze poza makrem asercji, makro tylko sprawdza wynik
	//configASSERT(xTaskCreate(i2cSlaveTransmit, "I2C slave tx", 128 * 8, NULL, tskIDLE_PRIORITY+1, &handlerTask_i2cSlaveTransmit));
	taskCreated = xTaskCreate(i2cSlaveReceive, "I2C slave rx", 128 * 32, NULL, tskIDLE_PRIORITY + 3, &handlerTask_i2cSlaveReceive);	// +3: najwyższy z tasków I2C - po ISR od razu ponowne uzbrojenie odbioru (i2c_slave_receive), skraca okno z KONTEKST 3.5 do µs
	configASSERT(taskCreated == pdPASS);
	taskCreated = xTaskCreate(i2cSlaveTransmit, "I2C slave tx", 128 * 32, NULL, tskIDLE_PRIORITY + 2, &handlerTask_i2cSlaveTransmit);
	configASSERT(taskCreated == pdPASS);
	
	
	//oddaje mutex, zasób jest dostępny dla pierwszego tasku, który się po niego zgłosi
	pPrintf->feedPrintf("%s Display leds task starting", main_TAG);
	taskCreated = xTaskCreate(humanMahineDisplayLeds, "Leds control", 128 * 8, NULL, tskIDLE_PRIORITY, &handlerTask_ledDisplay);	//tworzy task dla diód sygnalizacyjnych (korzystają z WS2812)
	configASSERT(taskCreated == pdPASS);
	pPrintf->feedPrintf("%s Backlight leds task starting", main_TAG);
	taskCreated = xTaskCreate(humanMahineBacklightLeds, "Backlight control", 128 * 8, NULL, tskIDLE_PRIORITY, &handlerTask_backlightDisplay);	//tworzy task dla dod podświetlenia (korzystają z WS2812)
	configASSERT(taskCreated == pdPASS);
	
	//konfiguruje kolejkę, która będzie zawierać elementy odpowiedzi z debounceAndGpiosCheckCallback
	pPrintf->feedPrintf("%s Buttons and encoders (aka keyboard) init", main_TAG);
	handlerQueue_MainKeyboard = NULL;
	handlerQueue_MainKeyboard = xQueueCreate(MAIN_KEYBOARD_QUEUE_LEN, sizeof(keyboardUnion));
	configASSERT(handlerQueue_MainKeyboard);
	
	//tworzy obiekt obsługujący klawiaturę
	static KEYBOARD klawiatura(handlerQueue_MainKeyboard, handlerTask_backlightDisplay);	//obiekt statyczny (.bss, nie stos taska main), konstruktor przy pierwszym wywołaniu
	handlerTask_keyboardQueueParametersParser = NULL;
	pPrintf->feedPrintf("%s Keyboard queue pareser task starting", main_TAG);

	taskCreated = xTaskCreate(keyboardQueueParametersParser, "Keyboard Param", 128 * 20, handlerQueue_MainKeyboard, tskIDLE_PRIORITY+1, &handlerTask_keyboardQueueParametersParser);	//tworzy taska, który parsuje, sprawdza dane które przerwania od klawiatury wipsały w kolejkę: handlerQueue_MainKeyboard, w przerwaniach nie można tego zrobić, bo zajęło by to za dużo czasu
	configASSERT(taskCreated == pdPASS);
	
	taskCreated = xTaskCreate(stepperMotorDataParser, "Stepper morot", 128 * 20, NULL, tskIDLE_PRIORITY, &handlerTask_stepperMotorDataPasrser);
	assert(taskCreated == pdPASS);
	//configASSERT(xTaskCreatePinnedToCore(stepperMotorDataParser, "StepMotParser", 3048, NULL, tskIDLE_PRIORITY + 1, &handlerTask_stepperMotor, TASK_TO_CORE1));
		
	taskCreated = xTaskCreate(btAudioReceivedDataParser, "BT audio", 1024 * 4, pBtAudio, tskIDLE_PRIORITY + 1, &handlerTask_btAudio);	//ramki BT od STM32 (On/Off - długie operacje A2DP); BT włącza się tylko komendą STM32; stos do zmierzenia
	configASSERT(taskCreated == pdPASS);

	taskCreated = xTaskCreate(i2cReceivedDataParser, "I2C parser", 128 * 20, NULL, tskIDLE_PRIORITY + 2, &handlerTask_i2cReceivedDataParser);	//tworzy taska, który parsuje, sprawdza dane otrzymane z i2c
	configASSERT(taskCreated == pdPASS);
	



/*
	#error Jak nie dam vTaskDelay nawer 100ms to wywala mi panic - jest to zwiazane z his->btAudioDeviceOff();	w 270 linijce bt.cpp
	Name : details
		Details:0x3ffd0acb "assert failed: void i2cEngin_slave::i2cSlaveTransmit() i2c_engine_slave.cpp:639 (0)"
		Default:0x3ffd0acb "assert failed: void i2cEngin_slave::i2cSlaveTransmit() i2c_engine_slave.cpp:639 (0)"
		Decimal:1073547979
		Hex:0x3ffd0acb
		Binary:111111111111010000101011001011
		Octal:07777205313
*/
	// S5 (2026-12-09): obejście vTaskDelay(100) usunięte - opisany wyżej panic startu BT rozwiązuje waitForUp() niżej:
	// BT startuje dopiero przy łączu UP (STM32 odczytał SYNC_ACK), więc pierwsze ramki BT nie trafiają w okno, w którym STM32 nie czyta.






	
	
	while (true)
	{
	         vTaskDelay(portMAX_DELAY);	 
	}
		
}




void init_uart() {
	uart_config_t uart_config = {
		.baud_rate = 115200,	//prędkość konsoli aplikacji - liczba w kodzie (decyzja użytkownika: sdkconfig może wrócić do domyślnych). !!! TA SAMA WARTOŚĆ MUSI BYĆ W SDKCONFIG: CONFIG_ESP_CONSOLE_UART_CUSTOM=y + CONFIG_ESP_CONSOLE_UART_BAUDRATE (sdkconfig i sdkconfig.defaults) - bootloader i monitor IDF biorą prędkość z sdkconfig; inna wartość = krzaki. 115200: logi idą przez task printujący (myPrintfTask), wolny UART nie blokuje tasków I2C / BT (KONTEKST_ESP32_PRINTF.md); 921600 tylko gdyby gubiły się logi
		.data_bits = UART_DATA_8_BITS,
		.parity = UART_PARITY_DISABLE,
		.stop_bits = UART_STOP_BITS_1,
		.flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
		.rx_flow_ctrl_thresh = 122,
		.source_clk =UART_SCLK_DEFAULT
	};

	uart_param_config(UART_NUM_0, &uart_config);
	uart_driver_install(UART_NUM_0, 256, 256, 0, NULL, 0);
}
