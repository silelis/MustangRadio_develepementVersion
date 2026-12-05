/*
 * esp32i2sComunicationDriver.h
 *
 *  Created on: Aug 2, 2024
 *      Author: dbank
 */

#ifndef SRC_ESP32I2CCOMUNICATIONDRIVER_H_
#define SRC_ESP32I2CCOMUNICATIONDRIVER_H_
#include <SileliS_code/comunication_i2cEngine.h>
#include "queue.h"
#include "task.h"
#include "semphr.h"
#include "comunication_calculate_checksum.h"
//#include <iostream>
#include "SileliS_code/myPrintfTask.h"

class esp32_i2cComunicationDriver {
public:
	enum i2cReceiveStates{
		idle,
		packageDataInReception,
		packageDataReceived,
		errorpackageDataInReception,
		timeoutpackageDataInReception
	};
	//struktura kontrolująca odbiór danych z esp32 (jeden odczyt ramki I2C_FRAME_LEN_ESP32_TO_STM32 B na jeden impuls INT). Zmieniana przez task odbioru (masterReceiveData / masterReceiveFromESP32_DMA)
	struct i2cRxMasterControl {
		volatile i2cReceiveStates state = i2cReceiveStates::idle;	//stan odbioru - ...InReception przed odczytem, ...Received / errorpackageDataInReception po odczycie; volatile - czytany przez task esp32I2cIntrrruptRequest
	};
	//stan łącza z esp32 (S1: boot ID obu stron; w krokach S3-S4 także DOWN/UP i keep-alive) - opis protokołu: comunicationProtocol.h (SYSTEM_I2C_*), plan: KONTEKST "SYNCHRONIZACJA ŁĄCZA"
	struct i2cLinkControl {
		uint16_t ownBootId = 0;				//boot ID STM32 - z RNG w konstruktorze (linkGenerateBootId), stały do restartu
		volatile uint16_t peerBootId = 0;	//boot ID ESP32 z ostatniego poprawnego SYNC_ACK (0 = jeszcze nieznany); volatile - pisany przez task parsera, czytany przez task i2cLink
	};
	static const uint8_t esp32i2cSlaveAdress_7bit = I2C_SLAVE_ADDRESS_ESP32; //7bit address
	esp32_i2cComunicationDriver(i2cMaster *pointer_to_i2cMasterObject);
	virtual ~esp32_i2cComunicationDriver();
	BaseType_t semaphoreTake__CountingSemaphore(void);
	void incrementInterruptRequestCountingSemaphore(void); //metoda wywoływana podczas wykrycia sygnały interrupt request, aby inkrementować semafor zliczający wystąpienia
	void isCountingSemaphoreOverflowed(void);
	//void seteDynamicmMemeoryAlocationError();

	//BaseType_t i2cMasterMutexTake(void);
	//BaseType_t i2cMasterMutexGive(void);
	//HAL_StatusTypeDef ping(void);
	HAL_StatusTypeDef masterReceiveData(i2cFrame_transmitQueue *dataFrame);

	HAL_StatusTypeDef masterTransmitData(i2cFrame_transmitQueue *dataFrame);

	void parseReceivedData(i2cFrame_transmitQueue I2CReceivedFrame);
	enum i2cReceiveStates getI2cRxMasaterState(void);
	void linkSupervise(void);	//nadzór łącza z esp32 - wywoływany cyklicznie przez task i2cLink (S1: SYNC do pierwszego SYNC_ACK)
protected:

private:
	i2cRxMasterControl i2cRxMaster;	//stan odbioru ramki z esp32
	i2cLinkControl i2cLink;			//stan łącza z esp32 (boot ID obu stron)
	uint16_t linkGenerateBootId(void);	//boot ID STM32 z RNG (przy błędzie RNG - z SysTick)
	BaseType_t linkSendSync(void);		//wysyła do esp32 ramkę SYNC (przez kolejkę TX)
	void SystemFrameParser(i2cFrame_transmitQueue receivedFrame);	//ramki I2C_COMMAND_GROUP_SYSTEM z esp32 - switch po podkomendzie
	void linkHandleSyncAck(i2cFrame_system *systemFrame);			//SYSTEM_I2C_SYNC_ACK - zapamiętanie boot ID esp32
	HAL_StatusTypeDef masterReceiveFromESP32_DMA(uint8_t *pData, uint16_t Size);

	const char *TAG = "ESP32 communication driver log:";
	BaseType_t isCrcSumCorreect(i2cFrame_transmitQueue I2CReceivedFrame,
			uint8_t crcSum);

	const uint8_t esp32InterruptRequestCountingSemaphore_MAX = 25;
	const uint16_t esp32CrcSumCounterError_MAX = 5;
	i2cMaster *pi2cMaster;//wskaźnik do obiektu obsługuj ącego komunikację stm'a32 jako i2c master
	SemaphoreHandle_t esp32IntrrruptRequest_CountingSemaphore;//uchwyt semafora zliczającego ilość wsytąpień esp32 interrupt request i ilość odczytów danych z esp32

	//zmienne kontrolujące wystąpieniue błędów
	BaseType_t esp32InrerruptRequest_CountingSemaphoreOverflowError;//zmienna informująca o tym, że nastąpiło przepełnienie "esp32IntrrruptRequest_CountingSemaphore", aka. zbyt wiele oczekujących komunikatów, co może wskazywać na błąd.
	BaseType_t esp32DynamicmMemeoryAlocationError;//zmienna mówiąza o tytm, że nastąpił błąd w dynamicxznej alokacji pamięcia
	uint16_t esp32CrcSumCounterError;
#warning zrobic obsługę błędów komunikacji (jeśli są błędy komunikacji i jeśli nie ma sygnału keep alive
	void giveESP32I2CInterfaceTimeForDataProcessing(void);	//przerwa ESP_I2C_BUS_DELAY po każdej transmisji - esp32 musi ponownie uzbroić odbiornik (opis w .cpp)
};

namespace parserFunction {
void keyboardToRadioMeny(i2cFrame_keyboardFrame *kbrdFrame);
void btAudioToBtAudioDevice(i2cFrame_btAudio *btAudioFrame);
}

#endif /* SRC_ESP32I2CCOMUNICATIONDRIVER_H_ */
