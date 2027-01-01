/*
 * esp32i2sComunicationDriver.h
 *
 *  Created on: Aug 2, 2024
 *      Author: dbank
 */

#ifndef SRC_ESP32I2CCOMUNICATIONDRIVER_H_
#define SRC_ESP32I2CCOMUNICATIONDRIVER_H_

#include <SileliS_code/enums_structs/comunication_esp32i2cComunicationDriver_enums_structs.h>
																		//typy klasy
#include <SileliS_code/comunication_i2cEngine.h>
#include "queue.h"
#include "task.h"
#include "semphr.h"
#include "comunication_calculate_checksum.h"
//#include <iostream>
#include "myPrintfTask/myPrintfTask.h"
#include <SileliS_code/menu_radioDeviceEnumToName.h>					//radioDeviceNameEnum_t - nadawca w led3RefreshToRadioMenu()

class esp32Link;														//łącze z esp32 (SYNC / KEEPALIVE, DOWN/UP) - comunication_esp32Link.h; tu
																		//tylko wskaźnik (bramki, zgłaszanie błędów transportu, ramki SYSTEM)

//Enumy i struktury: comunication_esp32i2cComunicationDriver_enums_structs.h - są częścią klasy.
class esp32_i2cComunicationDriver : public esp32_i2cComunicationDriverTypes {
public:
	static const uint8_t esp32i2cSlaveAdress_7bit = I2C_SLAVE_ADDRESS_ESP32;
																		//7bit address
	esp32_i2cComunicationDriver(i2cMaster *pointer_to_i2cMasterObject);
	virtual ~esp32_i2cComunicationDriver();
	BaseType_t semaphoreTake__CountingSemaphore(void);
	void incrementInterruptRequestCountingSemaphore(void);				//metoda wywoływana podczas wykrycia sygnały interrupt request, aby
																		//inkrementować semafor zliczający wystąpienia
	void isCountingSemaphoreOverflowed(void);
	//void seteDynamicmMemeoryAlocationError();

	//BaseType_t i2cMasterMutexTake(void);
	//BaseType_t i2cMasterMutexGive(void);
	//HAL_StatusTypeDef ping(void);
	HAL_StatusTypeDef masterReceiveData(i2cFrame_transmitQueue *dataFrame);

	HAL_StatusTypeDef masterTransmitData(i2cFrame_transmitQueue *dataFrame);

	void parseReceivedData(i2cFrame_transmitQueue I2CReceivedFrame);
	enum i2cReceiveStates getI2cRxMasaterState(void);
	void attachLink(esp32Link *pointer_to_esp32Link);					//podłącza obiekt łącza (bramki, błędy transportu, ramki SYSTEM) - raz, przed
																		//startem tasków I2C
	void discardPendingInterruptRequests(void);							//kasuje zaległe impulsy INT (semafor zliczający) - woła esp32Link::setDown()
																		//przy przejściu w DOWN
protected:
private:
	i2cRxMasterControl i2cRxMaster;										//stan odbioru ramki z esp32
	esp32Link *pLink = nullptr;											//łącze z esp32 (attachLink) - stan DOWN/UP dla bramek, zgłaszanie błędów
																		//transportu, parser ramek SYSTEM
	HAL_StatusTypeDef masterReceiveFromESP32_DMA(uint8_t *pData, uint16_t Size);

	const char *TAG = "ESP32 communication driver log:";
	BaseType_t isCrcSumCorreect(i2cFrame_transmitQueue I2CReceivedFrame,
			uint8_t crcSum);

	const uint8_t esp32InterruptRequestCountingSemaphore_MAX = 25;
	i2cMaster *pi2cMaster;												//wskaźnik do obiektu obsługuj ącego komunikację stm'a32 jako i2c master
	SemaphoreHandle_t esp32IntrrruptRequest_CountingSemaphore;			//uchwyt semafora zliczającego ilość wsytąpień esp32 interrupt request i ilość
																		//odczytów danych z esp32

	//zmienne kontrolujące wystąpieniue błędów
	BaseType_t esp32InrerruptRequest_CountingSemaphoreOverflowError;	//zmienna informująca o tym, że nastąpiło przepełnienie
																		//"esp32IntrrruptRequest_CountingSemaphore", aka. zbyt wiele oczekujących
																		//komunikatów, co może wskazywać na błąd.
	BaseType_t esp32DynamicmMemeoryAlocationError;						//zmienna mówiąza o tytm, że nastąpił błąd w dynamicxznej alokacji pamięcia
#warning zrobic obsługę błędów komunikacji (jeśli są błędy komunikacji i jeśli nie ma sygnału keep alive
	void giveESP32I2CInterfaceTimeForDataProcessing(void);				//przerwa ESP_I2C_BUS_DELAY po każdej transmisji - esp32 musi ponownie uzbroić
																		//odbiornik (opis w .cpp)
};

namespace parserFunction {
void keyboardToRadioMeny(i2cFrame_keyboardFrame *kbrdFrame);
void btAudioToBtAudioDevice(i2cFrame_btAudio *btAudioFrame);
void esp32LinkUpToRadioMenu(void);										//łącze z esp32 UP (woła esp32Link::handleSyncAck) - zlecenie ReturnInit
																		//bieżącego urządzenia: klawisz wirtualny ESP32_LINK_RESTORED_VIRTUAL_KEYBOARD
																		//do kolejki menu (opis w .cpp)
BaseType_t esp32LinkLostToRadioMenu(void);								//S4c: łącze z esp32 DOWN zbyt długo (esp32Link::checkDownTooLong, Release) -
																		//zlecenie power off: klawisz wirtualny
																		//ESP32_LINK_LOST_POWER_OFF_VIRTUAL_KEYBOARD do kolejki menu (opis w .cpp)
void led3RefreshToRadioMenu(radioDeviceEnumToName::radioDeviceNameEnum_t sender);
																		//zmiana stanu diody statusu (led3) urządzenia sender - klawisz wirtualny
																		//LED3REFRESH_VIRTUAL_KEYBOARD do kolejki menu TYLKO gdy sender = bieżący
																		//węzeł menu (opis w .cpp)
}

#endif /* SRC_ESP32I2CCOMUNICATIONDRIVER_H_ */
