#include "tasksFunctions.h"
#include "tasksFunctions/tasksFunctionsLeds.h"
#include "tasksFunctions/tasksFunctionsStepperMotor.h"
#include "tasksFunctions/tasksFunctionsBtAudio.h"
#include "tasksFunctions/tasksFunctionsStorage.h"
#include "i2c_engine/i2c_engine_slave.h"
#include "i2c_engine/i2c_link_stm32.h"	// łącze ze STM32 (SYNC / KEEPALIVE) - parser ramek SYSTEM, app_main (waitForUp)
#include "powerOff/powerOff.h"	// radioPowerOff() - długie POWER, gdy klawisza nie da się wysłać (łącze DOWN)
#include <new>	// std::nothrow
#include "common/myPrintfTask/myPrintfTask.h"	// logi przez task printujący (pPrintf->feedPrintf) - klasa wspólna z STM32

static BaseType_t esp32PrepareKbrdDataAndSent_to_QueueSend(const i2cFrame_keyboardFrame * pvItemToQueue, size_t itemSize);


//static QueueHandle_t handlerQueue_i2cSlaveSetBuffer_keyboard;		//wskaźnik do kolejki przechowującej dane jakie mają być wysłane po i2c z ESP32 do STM32
//static SemaphoreHandle_t handlerMutex_ledDisplay_Backlight;	//mutex synchronizujący wyświetlanie komunikatów ledów (source, equaliser, error) i podświetlenia (backlight);

//static NVS* pSTORAGE;					//obiekt zapisujący i czytający dane z NCS ESP32
//extern LEDS_BACKLIGHT *pLedDisplay;		//obiekt sterujący pracą ledów (diody i backlioght)
//static 	StepperOptoPowerOFF * pMotor;	//obiekt sterujący pracą silnika krokowego, jego krańcówej i power off radia
/*static*/ i2cEngin_slave *p_i2cSlave;		//obiekt sterujący komunikacją z stm32 po szynie i2c
myPrintfTask *pPrintf = nullptr;	//logi przez task printujący (feedPrintf) - klasa wspólna z STM32; tworzony NA POCZĄTKU taskFunctionsStaticHandlersInit()

/*---------------------------------------------------------------
 * Task printujący: wypisuje logi z kolejki pPrintf (feedPrintf
 * w dowolnym tasku tylko wkłada tekst - nie czeka na UART; wzorzec
 * STM32 printfTask). Niski priorytet - wypisywanie nie zabiera
 * czasu taskom I2C / BT (KONTEKST_ESP32_PRINTF.md).
 * Parameters:
 * void *nothing - nieużywany
 * Returns:
 * NONE
 *---------------------------------------------------------------*/
static void printfTask(void *nothing)
{
	i2cFrame_transmitQueue itemToPrint;
	for (;;)
	{
		if (pPrintf->QueueReceive(&itemToPrint, portMAX_DELAY) == pdTRUE)
		{
			pPrintf->myPrintf(itemToPrint);	// myPrintf() sam zwalnia itemToPrint.pData - nie usuwać ponownie (double free)
		}
	}
}

stm32Link *p_stm32Link = nullptr;	//łącze ze STM32 (stan DOWN/UP, SYNC_ACK / KEEPALIVE_ACK) - parser ramek SYSTEM, app_main; transport dostaje wskaźnik przez attachLink()


/*---------------------------------------------------------------
* Funkcja, która poowinna być wywołana jak najwcześniej, a której
* zadaniem jest zainicjowanie handlerów, które sa niezbedne do
* prawidłowego działania tasków. Handlery w obrębie includa są
* GLOBALNE, ale jako, że mają atrybut STATIC nie są widoczna poza
* jego obrębem.
* Parameters:
* NONE
* Returns:
* NONE
 *---------------------------------------------------------------*/ 
void taskFunctionsStaticHandlersInit(void)
{
	//logi: obiekt + task printujący PRZED wszystkimi innymi obiektami (ich konstruktory logują przez pPrintf->feedPrintf)
	static myPrintfTask printfTaskObject(PRINTF_TASK_QUEUE_LEN);	//obiekt statyczny jak pozostałe
	pPrintf = &printfTaskObject;
	BaseType_t printfTaskCreated = xTaskCreate(printfTask, "Printf", 1024 * 3, NULL, tskIDLE_PRIORITY + 1, NULL);	//+1: na samym idle przy BT mógłby nie dostawać CPU; stos 3 KB (printf / fwrite) - do zmierzenia
	configASSERT(printfTaskCreated == pdPASS);

	//tworzenie obiektu i2cSlave komunikującewgo się STM32 po szynie i2c
	pPrintf->feedPrintf("I2C slave bus init");
	static i2cEngin_slave i2cSlaveObject(I2C_SLAVE_PORT, I2C_SLAVE_PIN_SDA, I2C_SLAVE_PIN_SCL, I2C_SLAVE_ADDRESS_ESP32, I2C_ADDR_BIT_LEN_7, I2C_SLAVE_INTERRUP_REQUEST_PIN);	//obiekt statyczny (.bss), konstruktor przy pierwszym wywołaniu (z app_main)
	p_i2cSlave = &i2cSlaveObject;
	static stm32Link stm32LinkObject(p_i2cSlave);	//łącze ze STM32 (boot ID, stan DOWN/UP); obiekt statyczny jak wyżej
	p_stm32Link = &stm32LinkObject;
	p_i2cSlave->attachLink(p_stm32Link);	//PRZED taskami I2C - bramka wysyłki i liczniki błędów korzystają z łącza
	
	
	//assert(p_i2cSlave);
	
	//tworzenie kolejki bufora nadawczego i2c
	//handlerQueue_i2cSlaveSetBuffer_keyboard = NULL;
	//configASSERT(handlerQueue_i2cSlaveSetBuffer_keyboard = xQueueCreate(I2C_SLAVESET_BUFFER_KEYBOARD_LEN, sizeof(i2cFrame_keyboardFrame))); 
	//configASSERT(handlerQueue_i2cSlaveSetBuffer_keyboard);
	//configASSERT(p_i2cSlave->addQueueToSet(handlerQueue_i2cSlaveSetBuffer_keyboard));

	
	
	
	
	
	
	
/*
	//tworzenie semafora dla punktu aktualizacji zmiennych przechowujących dane o ledach
	handlerMutex_ledDisplay_Backlight = NULL; //czyści wskaźnik mutex'u dla podświetlenia	i diód sygnalizacyjnych, bo kilka tasków bedzi ekorzystać z linii komunikacyjnej WS2812 		
	handlerMutex_ledDisplay_Backlight = xSemaphoreCreateBinary();	//tworzy mutex dla podświetlenia
	configASSERT(handlerMutex_ledDisplay_Backlight);
	xSemaphoreGive(handlerMutex_ledDisplay_Backlight);	
*/
	
	
	
	
	
	//tworzy obiekt obsługujący NVS flash radio
	pPrintf->feedPrintf("NVS storage init");
	static NVS storageObject(NVS_RADIO_CONFIG_NAMESPACE);	//obiekt statyczny (.bss), konstruktor przy pierwszym wywołaniu (z app_main)
	pSTORAGE = &storageObject;
	//storage->CAUTION_NVS_ereaseAndInit(NVS_EREASE_COUNTDOWN_TIME);
	
	//tworzy obiekt obsługujący ledy sygnalizacyjne i podświetlenia
	pPrintf->feedPrintf("Backlight and display leds init");
	static LEDS_BACKLIGHT ledDisplayObject(LED_DISPLAY_GPIO, LED_DISPLAY_LEDS_QUANTITY, LED_AUDIO_SOURCE_POSITION_IN_WIRE, LED_PERIPHERY_SOURCE_POSITION_IN_WIRE, LED_ERROR_POSITION_IN_WIRE, LED_PIXEL_FORMAT_GRB, LED_DISPLAY_MODEL);	//jak wyżej
	pLedDisplay = &ledDisplayObject;
	pLedDisplay->ledStripClearAll();
	
	//tworzy obiekt obsługujący szyne i2c master komunikującą się z  MCP23008
	pPrintf->feedPrintf("I2C master bus init");
	static i2cEngin_master i2cMasterObject(I2C_MASTER_PORT, I2C_MASTER_PIN_SDA, I2C_MASTER_PIN_SCL);	//obiekt statyczny (.bss), konstruktor przy pierwszym wywołaniu (z app_main)
	i2cEngin_master *p_i2cMaster = &i2cMasterObject;

	/*
	// sprawdza czy MCP23008 jest dostępny na szynie i2c
	assert(!p_i2cMaster->i2cPing(MCP23008_I2C_DEVICE_OPCODE));
	//tworzy obiekt obsługujący transmisję danych z MCP23008
	*/


	pPrintf->feedPrintf("MCP23008 on I2C master bus init");
	static MCP23008 MCP23008Object(MCP23008_I2C_DEVICE_OPCODE, p_i2cMaster, I2C_MASTER_SPEED);	//jak wyżej
	MCP23008* p_MCP23008 = &MCP23008Object;



	//tworzy obiekt obsługujący silnik krokowy, krańsówki i power off radia
	pPrintf->feedPrintf("Stepper motor and powerOFF gpio init");
	static StepperOptoPowerOFF motorObject(p_MCP23008);	//jak wyżej
	pMotor = &motorObject;

	//tworzy obiekt BT (Off, piny I2S high-Z) - PRZED taskami: parser I2C przekazuje do niego ramki BT
	pPrintf->feedPrintf("Bluetooth audio init");
	static bt_audio_sink btAudioObject(I2S_PIN_BCK, I2S_PIN_WS, I2S_PIN_DATA);	//jak wyżej; ramki stanu OFF z konstruktora odpadają na bramce (łącze jeszcze DOWN)
	pBtAudio = &btAudioObject;

}


/*---------------------------------------------------------------
* Lokalna funkcja odpowiadająca za wyłaczenia zasilania hardware'u
* wykonane przez ESP32
* Parameters:
* NONE
* Returns:
* NONE
*---------------------------------------------------------------*/ 
//static void hardwarePowerOFF(void)
//{
//	pMotor->radioPowerOFF();
//}

/*---------------------------------------------------------------
* Lokalna funkcja potrzebna na etapie programownaia. Poprzez tę 
* funkcję sprawdzam czy do taska parsującego dane z klawiatury
* wpływają popraswen dane i dane sa poprawenie przetważane
* Parameters:
* keyboardUnion DataToParse - unia zawierająca dane na temat stanu
*				klawiszy
* Returns:
* NONE
*---------------------------------------------------------------*/ 
static void keyboardQueueParametersParserPrintf(keyboardUnion DataToParse)
{
	switch (DataToParse.array[0])
	{
	case HMI_INPUT_BUTTON:
	case HMI_INPUT_BUTTON_LONG_AND_PRESSED:	
		pPrintf->feedPrintf("KBRD %c: %x", DataToParse.array[0], DataToParse.kbrdValue.value);					
		break;	
	case HMI_INPUT_VOLUME:
	case HMI_INPUT_EQUALISER:
		//if ((DataToParse.encoderValue.value == ENCODER_PULSED_PER_DETANT) || (DataToParse.encoderValue.value == -ENCODER_PULSED_PER_DETANT))
		pPrintf->feedPrintf("ENC %c: %d", DataToParse.array[0], DataToParse.encoderValue.value);
		break;
	}
	
}


/*---------------------------------------------------------------
* Lokalna funkcja, ktora sprawdza czy dane otrzymane z obsługi
* przerwania klawiatury są poprawne (chodzi głównie o dane z
* enkodera, gdzie jeśli wartość nie jest równa +detand lub -detand
* to nastąpił błąd debounceowania enkodera i uszkodzonych danych
* nie warto wysyłać do MCU mastera).
* Parameters:
* keyboardUnion keyboardDataToCheck - unia zawierająca dane z
*		klawiatury jakie należy sprawdziź pod kątem ich poprawności
* Returns:
* bool - pdTrue jeśli dane są poprawne, pdFalse jeśli dane nie są
*		poprawne.
*---------------------------------------------------------------*/ 
static bool keyboardQueueParameters_isComunicationWithI2CMasterRequired(keyboardUnion keyboardDataToCheck)
{
	//sprawdza czy dane do parsowania pochodzą z przyciskow (short press/ long on press/ long press release)
	if ((keyboardDataToCheck.array[0] == HMI_INPUT_BUTTON) || (keyboardDataToCheck.array[0] == HMI_INPUT_BUTTON_LONG_AND_PRESSED))
	{
		return pdTRUE; 
	}
			
	//sprawdza czy dane do parsowania pochodzą z enkoderów
	if ((keyboardDataToCheck.array[0] == HMI_INPUT_VOLUME) || (keyboardDataToCheck.array[0] == HMI_INPUT_EQUALISER))
	{
		//sprawdza czy dane z enkoderów sa poprawne, tzn. czy są równie +/- encoder detant
		if ((keyboardDataToCheck.encoderValue.value == ENCODER_PULSED_PER_DETANT) || (keyboardDataToCheck.encoderValue.value == -ENCODER_PULSED_PER_DETANT)) {
			return pdTRUE;
		}
	}
	return pdFALSE;
}

/*---------------------------------------------------------------
* Lokalna funkcja, ktora sprawdza czy dane otrzymane z klawiatury
* to LONG BUT_0 lub LONG BUT0+BUT6. Jeśli tak to realizowany jest
* restart radio (bez zapisywania NVS) lub restart radio z resetem
* NVS.
* Parameters:
* keyboardUnion keyboardDataToCheck - unia zawierająca dane z
*		klawiatury jakie należy sprawdziź pod kątem ich poprawności
* Returns:
* NONE
*---------------------------------------------------------------*/ 
static void keyboardQueueParameters_isEmergencyResetRequired(keyboardUnion keyboardDataToCheck)
{
	printf("Queue feeding error\n");
	if (keyboardDataToCheck.kbrdValue.input == HMI_INPUT_BUTTON)	//long press release button event
	{
		switch (keyboardDataToCheck.kbrdValue.value)
		{
		case (0xfe):			//BUT0	long presses = musi być taki sam jak w keyboardToFunction_buttonDefinitions.h STM32 dla POWER_ON_OFF_LONG_PRESS
		//case (LONG_PRESS_BIT_MASK | (0xff & ~(1 << 0))):			//BUT0	presses	= emergency reset aka {'B', 0xfe}
			printf("Emergency hardware restart\n");
			//hardwarePowerOFF();
			radioPowerOff("POWER long press, key not sent to STM32 (link DOWN)");	//lokalny power off - powerOff.cpp
			break;
		case (0xa3):			// BUT2_BUT3_BUT4_EQUALIZER_LONG_RELEASED = musi być taki sam jak w keyboardToFunction_buttonDefinitions.h STM32 dla RESET_TO_DEFAULT 
			//case (LONG_PRESS_BIT_MASK | (0xff & ~(1 << 2) & ~(1 << 3) & ~(1 << 4) & ~(1 << 6))): //BUT0+BUT6 presses = NVS reset + emergency reset  aka {'b', 0xa3}     BUT2_BUT3_BUT4_EQUALIZER_LONG_RELEASED
			printf("Emergency NVS reset\n");
			pSTORAGE->CAUTION_NVS_ereaseAndInit(10);
			printf("Please restart device\n");
			break;
		}
	}				
}


/*---------------------------------------------------------------
* Funkcja sprawdza czy wartości znajdujące się w kolejce klawiatury
* są poprawne (*głównie chodszi tutaj o wartości z enkoderów) i
* jeśli sa poprawne to przekazuje je do kolejki i2cFrame (kolejka
* z której dane są wysyłane do stm32).
* Parameters:
* void *parameters - uchwyt do kolejki zawiwerasjącej dane
*				z przerwania klawiatury
* Returns:
* NONE
*---------------------------------------------------------------*/ 
void keyboardQueueParametersParser(void *parameters)
{
	QueueHandle_t handlerParameterAsKeyboard = (QueueHandle_t) parameters; //uchwyt który przekazuje fo taska parametr z funkcji MAIN (handlerQueue_MainKeyboard
	//bool isComunicationWithI2CMasterRequired;// = pdFALSE;
	//BaseType_t queueFeedRetVal;
	keyboardUnion keyboardDataToParse;		//bufor do którego będa kopiowane dane z kolejki klawiatury, i który bedzi eporzetwarzany w pętli for
	//keyboardDataToParse.array[0] = 0;		//zerowanei bufora
	//keyboardDataToParse.array[1] = 0;		//zerowanei bufora
	i2cFrame_keyboardFrame kbrdDataToI2CSlaveTransmittQueueTemoraryVariable;
		
	//keyboardDataToI2cTransmittQueue.frameSize = sizeof(keyboardDataToI2cTransmittQueue.frameSize) + sizeof(keyboardDataToI2cTransmittQueue.commandGroup) + sizeof(keyboardDataToI2cTransmittQueue.commandData);
	kbrdDataToI2CSlaveTransmittQueueTemoraryVariable.i2cframeCommandHeader.commandGroup = I2C_COMMAND_GROUP_KEYBOARD;
	kbrdDataToI2CSlaveTransmittQueueTemoraryVariable.i2cframeCommandHeader.dataSize = sizeof(i2cFrame_keyboardFrame);
	for (;;)
	{
		if (xQueueReceive(handlerParameterAsKeyboard, &keyboardDataToParse, portMAX_DELAY))
		{
			if (keyboardQueueParameters_isComunicationWithI2CMasterRequired(keyboardDataToParse))		//sprawdza czy dane z przerwania klawiatury są poprawne, jeśli tak to przystępuje do ich przesłania do kolejki nadawczej I2C slave
			{
				memcpy(&kbrdDataToI2CSlaveTransmittQueueTemoraryVariable.keyboardData, &keyboardDataToParse, sizeof(keyboardUnion));
				
				kbrdDataToI2CSlaveTransmittQueueTemoraryVariable.i2cframeCommandHeader.crcSum = (uint8_t) calculate_checksum(&kbrdDataToI2CSlaveTransmittQueueTemoraryVariable, sizeof(i2cFrame_keyboardFrame));
				
				
				

				#warning zastanowić się jak poprawić funkcję "esp32PrepareKbrdDataAndSent_to_QueueSend" bo to proteza, która nie za bardzo mi się podoba
				//if (p_i2cSlave->pTransmitQueueObject->esp32PrepareKbrdDataAndSent_to_QueueSend(&kbrdDataToI2CSlaveTransmittQueueTemoraryVariable, sizeof(i2cFrame_keyboardFrame)) != pdTRUE/*ESP_OK*/)	//to nigdy nie zajdzie, bo kolejka zawsze będzie karmiona, bo zawsze karmi inną
				if(esp32PrepareKbrdDataAndSent_to_QueueSend(&kbrdDataToI2CSlaveTransmittQueueTemoraryVariable, sizeof(i2cFrame_keyboardFrame)) != pdTRUE)	//to nigdy nie zajdzie, bo kolejka zawsze będzie karmiona, bo zawsze karmi inną
				{
					#warning   obsługę błędów komunikacji (jeśli są błędy komunikacji i jeśli nie ma sygnału keep alive, nie wiem czy tutaj ale zrobnić
					keyboardQueueParameters_isEmergencyResetRequired(kbrdDataToI2CSlaveTransmittQueueTemoraryVariable.keyboardData);
				}
				//----------------------------------------------------------------------//
				//poniższa funkcja jest tylko do celów debugowania poprawności programu
				//keyboardQueueParametersParserPrintf(keyboardDataToParse);
			}		
		}
	}
}

/*---------------------------------------------------------------
* Funkcja statyczna (lokalna) której zadaniem jest wpisane danych
* pochodzących z klawiatury do bufora nadawczego esp32 po i2c jako
* slave. Dane wysyłane są do i2c master.
* Parameters:
* const i2cFrame_keyboardFrame * pvItemToQueue - struktura zawierająca
							dane odczytane z klawiatury
* size_t itemSize		- rozmiar struktury i2cFrame_keyboardFrame
* Returns:
* BaseType_t  - pdTrue lub pdFALSE
*---------------------------------------------------------------*/ 
static BaseType_t esp32PrepareKbrdDataAndSent_to_QueueSend(const i2cFrame_keyboardFrame * pvItemToQueue, size_t itemSize)
{
	i2cFrame_transmitQueue dataToTransmitQueue;
	//dataToTransmitQueue.pData = new char[sizeof(itemSize)];	// [BUG] heap corruption: sizeof(itemSize) = 4 bajty (rozmiar size_t), ale memcpy kopiuje itemSize bajtów → przepisanie poza bufor
	dataToTransmitQueue.pData = new (std::nothrow) char[itemSize];	// [FIX] poprawna alokacja: itemSize bajtów; nothrow: przy braku pamięci nullptr -> assert niżej
	assert(dataToTransmitQueue.pData);
	if (dataToTransmitQueue.pData != NULL)
	{
		memcpy(dataToTransmitQueue.pData, pvItemToQueue, itemSize);
		dataToTransmitQueue.dataSize = itemSize;
		///*********************/
		/*			if (xQueueSend(this->handler_Queue, &dataToTransmitQueue, pdMS_TO_TICKS(700)) == pdTRUE)
					{
						return pdTRUE;
			}
			else
			{
				this->QueueDeleteDataFromPointer(dataToTransmitQueue);
				//delete[] static_cast<char*>(pointerToData);
				return pdFALSE;
			}	*/
			///*********************/			
		//return this->QueueSend(&dataToTransmitQueue);
		//return p_i2cSlave->pTransmitQueueObject->QueueSend(&dataToTransmitQueue);
		//return p_i2cSlave->slaveTransmit(dataToTransmitQueue);
		return p_i2cSlave->i2cSendDataToTransisionQueue(&dataToTransmitQueue);
		
		
/*		if (p_i2cSlave->slaveTransmit(dataToTransmitQueue) == ESP_OK)
			return pdTRUE;
		else
			return pdFALSE;		*/
	}
	else
	{
		return pdFALSE;
	}	
}

/*
void humanMahineBacklightLeds(void *lnothing)
{
	colorSet baclightLedsLocal;
	baclightLedsLocal.primary = { 120, 120, 120 };
	const uint8_t COLOR_DIFFERENCE = 50;
		
	//xSemaphoreTake(handlerMutex_ledDisplay_Backlight, portMAX_DELAY);
	pLedDisplay->MutexTake(portMAX_DELAY);
	pLedDisplay->ledStripSet_backlightLeds(baclightLedsLocal.primary);
	pLedDisplay->ledStripRefresh();
	
	if (baclightLedsLocal.primary.red <= 127)
	{
		baclightLedsLocal.secondary.red = baclightLedsLocal.primary.red + COLOR_DIFFERENCE;
	}
	else
	{
		baclightLedsLocal.secondary.red = baclightLedsLocal.primary.red - COLOR_DIFFERENCE;
	}
	if (baclightLedsLocal.primary.green <= 127)
	{
		baclightLedsLocal.secondary.green = baclightLedsLocal.primary.green + COLOR_DIFFERENCE;
	}
	else
	{
		baclightLedsLocal.secondary.green = baclightLedsLocal.primary.green - COLOR_DIFFERENCE;
	}
	
	if (baclightLedsLocal.primary.blue <= 127)
	{
		baclightLedsLocal.secondary.blue = baclightLedsLocal.primary.blue + COLOR_DIFFERENCE;
	}
	else
	{
		baclightLedsLocal.secondary.blue = baclightLedsLocal.primary.blue - COLOR_DIFFERENCE;
	}
	//xSemaphoreGive(handlerMutex_ledDisplay_Backlight);
	pLedDisplay->MutexGive();
	
	
		
	for (;;)
	{
		vTaskSuspend(NULL);
		//xSemaphoreTake(handlerMutex_ledDisplay_Backlight, portMAX_DELAY);
		pLedDisplay->MutexTake(portMAX_DELAY);
		pLedDisplay->ledStripSet_backlightLeds(baclightLedsLocal.secondary);
		pLedDisplay->ledStripRefresh();
		//xSemaphoreGive(handlerMutex_ledDisplay_Backlight);
		pLedDisplay->MutexGive();
		vTaskDelay(pdMS_TO_TICKS(150));
		
		//xSemaphoreTake(handlerMutex_ledDisplay_Backlight, portMAX_DELAY);
		pLedDisplay->MutexTake(portMAX_DELAY);
		pLedDisplay->ledStripSet_backlightLeds(baclightLedsLocal.primary);
		pLedDisplay->ledStripRefresh();
		//xSemaphoreGive(handlerMutex_ledDisplay_Backlight);
		pLedDisplay->MutexGive();
	}
}

void humanMahineDisplayLeds(void *nothiong)
{
	hmiLeds ledsLocal;
	const uint16_t blinkTime = LED_DISPLAY_BLINK_TIME;
	
	ledsLocal.errorLed.primary = { 128, 0, 0 };
	ledsLocal.errorLed.secondary = {0, 0, 0 };	
	
	ledsLocal.sourceLed.primary = { 0, 0, 0 };	
	ledsLocal.sourceLed.secondary = { 0, 0, 0 };	
	
	ledsLocal.equaliserLed.primary = { 0, 0, 0 };	
	ledsLocal.equaliserLed.secondary = { 0, 0, 0 };
	
	
	uint8_t ledsPrimarySecondary = 0;
	i2cFrame_transmitQueue tempBuffer;
	
	for (;;)
	{
		//xSemaphoreTake(handlerMutex_ledDisplay_Backlight, portMAX_DELAY);
		if (pLedDisplay->QueueReceiveFormI2cParsingTask(&tempBuffer, pdMS_TO_TICKS(LED_DISPLAY_BLINK_TIME)) == pdTRUE)
		{
			//i2cFrame_hmiLeds* tempHmiLedsFrame;
			//tempHmiLedsFrame = (i2cFrame_hmiLeds*) tempBuffer.pData; 
			//memcpy(&ledsLocal, &tempHmiLedsFrame->ledsData, sizeof(hmiLeds));
			memcpy(&ledsLocal, tempBuffer.pData + sizeof(i2cFrame_commonHeader), sizeof(hmiLeds));
			pLedDisplay->QueueDeleteDataFormI2cParsingTask(tempBuffer);
		}
		
		
		
		pLedDisplay->MutexTake(portMAX_DELAY);
			
			if (pLedDisplay->areEqual(&ledsLocal.equaliserLed)&&
				pLedDisplay->areEqual(&ledsLocal.errorLed)&&
				pLedDisplay->areEqual(&ledsLocal.sourceLed))		//if all leds primary == secondary
		{
			pLedDisplay->ledStripSet_sourceLed(ledsLocal.sourceLed.primary);								
			pLedDisplay->ledStripSet_equaliserLed(ledsLocal.equaliserLed.primary);
			pLedDisplay->ledStripSet_errorLed(ledsLocal.errorLed.primary);

			pLedDisplay->ledStripRefresh();

			
			//xSemaphoreGive(handlerMutex_ledDisplay_Backlight);
			pLedDisplay->MutexGive();
			if (pLedDisplay->QueueMessagesWaiting() == 0)
			{
				extern TaskHandle_t handlerTask_ledDisplay;
				//vTaskSuspend(NULL); //all primary == secondary so suspend this task
				vTaskSuspend(handlerTask_ledDisplay);
			}
		}
		else		
		{																										//if at least one led primary != secondary
			
			switch (ledsPrimarySecondary)
			{
			case 0:
				pLedDisplay->ledStripSet_equaliserLed(ledsLocal.equaliserLed.primary);
				pLedDisplay->ledStripSet_errorLed(ledsLocal.errorLed.primary);
				pLedDisplay->ledStripSet_sourceLed(ledsLocal.sourceLed.primary);
				ledsPrimarySecondary = 1; //next time leds flip to secondary color
				break;
			case 1:
				pLedDisplay->ledStripSet_equaliserLed(ledsLocal.equaliserLed.secondary);
				pLedDisplay->ledStripSet_errorLed(ledsLocal.errorLed.secondary);
				pLedDisplay->ledStripSet_sourceLed(ledsLocal.sourceLed.secondary);
				ledsPrimarySecondary = 0; //next time leds flip to primary color
				break;
				
			}
			
			pLedDisplay->ledStripRefresh();
			pLedDisplay->MutexGive();
			pLedDisplay->blinkTimeDelayLoop();
			
			
			
			//vTaskDelay(pdMS_TO_TICKS(LED_DISPLAY_BLINK_TIME));													//wait 1s till change color
		}
	}
}
 */

/*
static TaskHandle_t handlerTask_stepperMotorCalibration = NULL;
static TaskHandle_t handlerTask_stepperMotorMove = NULL;

static void stepperMotorCalibration(void* nothing)
{	uint16_t beginOffest;
	uint16_t endOffset;
	
	if(pSTORAGE->get_u16(NVS_KEY_MOTOR_BEGIN_OFFSET, &beginOffest)!= ESP_OK){
		beginOffest = 0;
	} 	
	if (esp_err_t retVal1 = pSTORAGE->get_u16(NVS_KEY_MOTOR_END_OFFSET, &endOffset) != ESP_OK)
	{
		endOffset = UINT16_MAX;	
	}
	vTaskSuspend(handlerTask_stepperMotorCalibration);
	for (;;)
	{
		if (pMotor->isCalibrated() == pdFALSE)
		{
			pMotor->measureSliderRange(beginOffest, endOffset);
		}
		
	}
}

static void stepperMotorMove(void* nothing)
{
	vTaskSuspend(handlerTask_stepperMotorMove);
	for (;;)
	{
		if (pMotor->isPositionReached() != pdTRUE)
		{
			pMotor->moveToVolatileDestinationPosition();
		}
		
	}
}


void stepperMotorDataParser(void *TaskParameters)
{
	configASSERT(xTaskCreatePinnedToCore(stepperMotorCalibration, "StepMotCalib", 3048, NULL, tskIDLE_PRIORITY + 1, &handlerTask_stepperMotorCalibration, TASK_TO_CORE1));
	configASSERT(xTaskCreatePinnedToCore(stepperMotorMove, "StepMotMov", 3048, NULL, tskIDLE_PRIORITY + 1, &handlerTask_stepperMotorMove, TASK_TO_CORE1));
	
	i2cFrame_transmitQueue tempBuffer;
	i2cFrame_stepper loclaStepperMotorFrame;
	for (;;)
	{
		if (pMotor->QueueReceiveFormI2cParsingTask(&tempBuffer, pdMS_TO_TICKS(100)) == pdTRUE)
		{
			memcpy(&loclaStepperMotorFrame, tempBuffer.pData, sizeof(i2cFrame_stepper));
			pMotor->QueueDeleteDataFormI2cParsingTask(tempBuffer);
			
			switch (loclaStepperMotorFrame.stepperData.stepperSubcommand)
			{
			case MOTOR_SUBCOMMAND_CALIBRATION:			//0x00
				pMotor->calibrationReset();	
				break;
			case MOTOR_SUBCOMMAND_GOTO_ABSOLUT:		//0x01
				pMotor->volatileDestinationBy_GotoAbsolutRange(loclaStepperMotorFrame.stepperData.stepperUnion.gotoPosition);
				break;
			case MOTOR_SUBCOMMAND_GOTO_IN_BOARDERS:	//0x02
				pMotor->volatileDestinationBy_GotoBoardertRange(loclaStepperMotorFrame.stepperData.stepperUnion.gotoPosition);
				break;
			case MOTOR_SUBCOMMAND_MOVE_BY_ABSOLUT:		//0x03
				pMotor->volatileDestinationBy_MoveByAbsoluteRange(loclaStepperMotorFrame.stepperData.stepperUnion.moveBy);	
				break;
			case MOTOR_SUBCOMMAND_MOVE_BY_BOARDER:		//0x04
				pMotor->volatileDestinationBy_MoveByBoarderRange(loclaStepperMotorFrame.stepperData.stepperUnion.moveBy);	
				break;
			case MOTOR_SUBCOMMAND_PERCENTS_ABSOLUT:	//0x05
				pMotor->volatileDestinationBy_PercentageAbsoluteRange(loclaStepperMotorFrame.stepperData.stepperUnion.percents);	
				break;
			case MOTOR_SUBCOMMAND_PERCENTS_BOARDER:	//0x06
				pMotor->volatileDestinationBy_PercentageBoarderRange(loclaStepperMotorFrame.stepperData.stepperUnion.percents);
				break;
			case MOTOR_SUBCOMMAND_POWER_OFF:		//0x07
				pMotor->radioPowerOffInSecond(loclaStepperMotorFrame.stepperData.stepperUnion.radioRestartCountdown);
				break;
			default:	// nieznana podkomenda - ramka odrzucona (pData już zwolniony wyżej), silnik bez zmian (dawniej assert)
				p_i2cSlave->i2cErrorHandler(I2C_ERR_UNKNOWN_SUBCOMMAND, (I2C_COMMAND_GROUP_STEPPER << 8) | loclaStepperMotorFrame.stepperData.stepperSubcommand);	// akcja DROP_FRAME
				break;
			}	
		}
		else
		{
			//sprawdza czy praca tasku zostałą zakończona
			if (
				eTaskGetState(handlerTask_stepperMotorCalibration) == eSuspended && pMotor->isCalibrated() &&
				eTaskGetState(handlerTask_stepperMotorMove) == eSuspended && pMotor->isPositionReached()) {
				//na wszelki wypadek sprawdza czy w kolejce do tasku nie ma żadnych nowych danych
				if (pMotor->QueueMessagesWaiting() == 0)
				{
					extern TaskHandle_t handlerTask_stepperMotorDataPasrser;
					//vTaskSuspend(NULL);
					//				vTaskSuspend(handlerTask_stepperMotorDataPasrser);
				}
			}
		}

		
		
		//sprawdza czy slider jest skalibrowany (jeśli NIE TO:)
		if (pMotor->isCalibrated() == pdFALSE)
		{
			// Sprawdź, czy task kalibracji nie jest zawieszony															
			if (eTaskGetState(handlerTask_stepperMotorCalibration) == eSuspended)
			{
				vTaskResume(handlerTask_stepperMotorCalibration);
			}
		}
		else //((pMotor->isCalibrated() == pdTRUE)
		{
			if (eTaskGetState(handlerTask_stepperMotorCalibration) != eSuspended)
			{
				vTaskSuspend(handlerTask_stepperMotorCalibration);
			}
			else if (!pMotor->isPositionReached() && eTaskGetState(handlerTask_stepperMotorMove) == eSuspended)
			{
				vTaskResume(handlerTask_stepperMotorMove);
			}
			else if (pMotor->isPositionReached() && (eTaskGetState(handlerTask_stepperMotorMove) != eSuspended))
			{
				vTaskSuspend(handlerTask_stepperMotorMove);
			}		
		}
	}
}

 */


void i2cSlaveTransmit(void *nothing)
{
	p_i2cSlave->i2cSlaveTransmit();
}

//Funkcja tasku zajmującego się odbieraniem otrzymanych przez i2c slave danych i przesyłaniem do kolejki danych.
// Dane trafiają do funkcji parsera i2c.
void i2cSlaveReceive(void *nothing)
{	
	p_i2cSlave->i2cSlaveReceive();
}

//Funkcja zajmuje się parsowaniem otrzymanych z i2cSlaveReceive danych
void i2cReceivedDataParser(void *nothing)
{	
	
	
	i2cFrame_transmitQueue parsingData;
	//parsingData.pData=nullptr_t;
	i2cFrame_commonHeader* fakeCommHeader; 
	uint8_t	crcSumCalculated;
	
	for (;;)
	{
		if(p_i2cSlave->i2cSlaveReceiveDataToDataParserQueue->QueueReceive(&parsingData, portMAX_DELAY)==pdTRUE)
		{
			//sprawdzanie czy CRC ma poprawną wartość
			fakeCommHeader = (i2cFrame_commonHeader*)parsingData.pData;
			
			crcSumCalculated = calculate_checksum(fakeCommHeader, fakeCommHeader->dataSize);
			if (crcSumCalculated == fakeCommHeader->crcSum)
			{
				//CRC sum correct - data correct
				p_stm32Link->reportRxCrcOk();	// S4b3b: licznik błędów CRC z rzędu - w obiekcie łącza
				switch (fakeCommHeader->commandGroup)
				{
					//case I2C_COMMAND_GROUP_KEYBOARD:	0x01
					//	break;
					case I2C_COMMAND_GROUP_SYSTEM:	//0x00
						p_stm32Link->SystemFrameParser(&parsingData);	// ramki łącza - stm32Link (switch po podkomendzie, przetwarzanie w locie)
						p_i2cSlave->i2cSlaveReceiveDataToDataParserQueue->QueueDeleteDataFromPointer(parsingData);	// ramka przetworzona w locie - pData zwalniany tutaj
						break;
					case I2C_COMMAND_GROUP_NVS: //0x02 - grupa jeszcze nieobsługiwana przez ESP32 (dawniej assert)
						p_i2cSlave->i2cErrorHandler(I2C_ERR_UNKNOWN_GROUP, fakeCommHeader->commandGroup);	// akcja DROP_FRAME
						p_i2cSlave->i2cSlaveReceiveDataToDataParserQueue->QueueDeleteDataFromPointer(parsingData);
						break;
					case I2C_COMMAND_GROUP_LEDS:	//0x03
						if (parsingData.dataSize != sizeof(i2cFrame_hmiLeds))	// CRC poprawne, ale długość nie pasuje do grupy - task diod skopiowałby sizeof(hmiLeds) spoza ramki
						{
							p_i2cSlave->i2cErrorHandler(I2C_ERR_LENGTH_GROUP_MISMATCH, (I2C_COMMAND_GROUP_LEDS << 8) | parsingData.dataSize);	// akcja DROP_FRAME
							p_i2cSlave->i2cSlaveReceiveDataToDataParserQueue->QueueDeleteDataFromPointer(parsingData);
							break;
						}
						pLedDisplay->QueueSendDataToLedTask(&parsingData);	//task diod czeka na kolejce (bez vTaskSuspend / vTaskResume) - ramka go budzi
						pLedDisplay->blinkTimeMultiplierSetMaxValue();	//jeżeli jest mryganie to natychniast zostanie przerwana petla opóźniajaca
						break;
					case I2C_COMMAND_GROUP_STEPPER:		//0x04
						if (parsingData.dataSize != sizeof(i2cFrame_stepper))	// jak wyżej (task silnika kopiuje sizeof(i2cFrame_stepper))
						{
							p_i2cSlave->i2cErrorHandler(I2C_ERR_LENGTH_GROUP_MISMATCH, (I2C_COMMAND_GROUP_STEPPER << 8) | parsingData.dataSize);	// akcja DROP_FRAME
							p_i2cSlave->i2cSlaveReceiveDataToDataParserQueue->QueueDeleteDataFromPointer(parsingData);
							break;
						}
						//extern TaskHandle_t handlerTask_stepperMotorDataPasrser;
						pMotor->QueueSendDataToMotorDataQueue(&parsingData);
						//vTaskResume(handlerTask_stepperMotorDataPasrser);
						break;
					case I2C_COMMAND_GROUP_BTAUDIO:		//0x05
						if (parsingData.dataSize != sizeof(i2cFrame_btAudio))	// jak wyżej (task BT kopiuje sizeof(i2cFrame_btAudio))
						{
							p_i2cSlave->i2cErrorHandler(I2C_ERR_LENGTH_GROUP_MISMATCH, (I2C_COMMAND_GROUP_BTAUDIO << 8) | parsingData.dataSize);	// akcja DROP_FRAME
							p_i2cSlave->i2cSlaveReceiveDataToDataParserQueue->QueueDeleteDataFromPointer(parsingData);
							break;
						}
						if (pBtAudio->QueueSendDataToBtAudioQueue(&parsingData) != pdTRUE)
						{
							pPrintf->feedPrintf("I2C parser: BT audio queue full - frame dropped");	//pData zwolniła już kolejka (i2cQueue4DynamicData::QueueSend przy błędzie)
						}
						break;
					default:
						//nie wiadomo do jakiej "commandGroup" należą dane więc jest jakiś bład trzeba je usunąć, aby nie było przepełnienia pamięci
						p_i2cSlave->i2cErrorHandler(I2C_ERR_UNKNOWN_GROUP, fakeCommHeader->commandGroup);	// akcja DROP_FRAME (dawniej assert); PRZED zwolnieniem - fakeCommHeader wskazuje pData
						p_i2cSlave->i2cSlaveReceiveDataToDataParserQueue->QueueDeleteDataFromPointer(parsingData);	
						break;
				}
			}
			else
			{
				p_stm32Link->reportRxCrcError();	// S4b3b: log z licznikiem; I2C_LINK_CRC_ERRORS_TO_DOWN z rzędu -> DOWN (zamiast dawnego assert -> restart ESP32)
				p_i2cSlave->i2cSlaveReceiveDataToDataParserQueue->QueueDeleteDataFromPointer(parsingData);	
			}
			
			
		}
	}
}