/*
 * ledsController.h
 *
 *  Created on: May 14, 2025
 *      Author: dbank
 */
#ifndef LEDSCONTROLLER_H_
#define LEDSCONTROLLER_H_

#include <SileliS_code/menu_radioMegaStruct.h>
#include "comunicationStructures.h"
#include "comunicationProtocol.h"
#include "i2c_slave_master_queueClass.h"
#include "comunication_calculate_checksum.h"

#define COLOR_RED 		{128, 0, 0}
#define COLOR_GREEN 	{0, 128, 0}
#define COLOR_BLUE 		{0, 0, 128}
#define COLOR_BLACK 	{0, 0, 0}
#define COLOR_WHITE 	{128, 128, 128}
#define COLOR_RED_GREEN 		{128, 128, 0}		//żółty
#define COLOR_RED_BLUE 		{128, 0, 128}		//magenta
#define COLOR_GREEN_BLUE 		{0, 128, 128}		//cyjan
#define COLOR_RED_GREEN_BLUE 	{128, 128, 128}		//biały (= COLOR_WHITE)
#define COLOR_ORANGE 			{128, 48, 0}		//pomarańczowy

//STAN ŹRÓDŁA na diodzie statusu (led3, errorLed): para kolorów primary, secondary (ten sam kolor = świeci ciągle);
//użycie w funkcji led3 urządzenia: pHmiLeds->setLedErrorBlinking(MEDIA_CONNECTED); + sendDataToI2cTransmitQueueLeds();
//kolejne stany dopisywać tutaj (radio w projektowaniu)
#define MEDIA_NOT_CONNECTED		COLOR_RED, COLOR_GREEN		//miga czerwony / zielony - BT: brak połączenia z telefonem
#define MEDIA_CONNECTED			COLOR_GREEN, COLOR_GREEN	//zielony ciągły - BT: telefon połączony, SD/USB: są pliki audio
#define MEDIA_NOT_INSERTED		COLOR_RED, COLOR_RED		//czerwony ciągły - SD/USB: brak nośnika
#define MEDIA_SCANNING			COLOR_GREEN, COLOR_ORANGE	//miga zielony / pomarańczowy - SD/USB: nośnik wykryty, montowanie / skan w toku
#define MEDIA_NO_AUDIO_FILE		MEDIA_NOT_CONNECTED			//ten sam kolor co MEDIA_NOT_CONNECTED - SD/USB: nośnik bez plików audio / błąd odczytu


class ledsController {
public:

	ledsController(i2cQueue4DynamicData *MasterTransmitToSlave_DataQueue);
	virtual ~ledsController();

	void setLedSourceBlinking(ws2812Color primary, ws2812Color secondary);
	void setLedSourceWithColor(ws2812Color color);
	void setLedSourceCleaned(void);

	void setLedEqualiserBlinking(ws2812Color primary, ws2812Color secondary);
	void setLedEqualiserWithColor(ws2812Color color);
	void setLedEqualiserCleaned(void);

	//led3 (errorLed): wołać TYLKO z xxx_Led3Refresh() urządzenia (task menu), tuż przed sendDataToI2cTransmitQueueLeds();
	//inne taski / parser: zapis stanu swojego urządzenia + parserFunction::led3RefreshToRadioMenu(swój enum) - inaczej kolor obcego urządzenia trafi na diodę bieżącego
	void setLedErrorBlinking(ws2812Color primary, ws2812Color secondary);
	void setLedErrorWithColor(ws2812Color color);
	void setLedErrorCleaned(void);

	//   void setLedBacklightAllBlinking(ws2812Color primary, ws2812Color secondary);
	//   void setLedBacklightAllWithColor(ws2812Color color);
	//   void setLedBacklightInRangeBlinking(ws2812Color primary, ws2812Color secondary, uint8_t from, uint8_t to);
	//   void setLedBacklightInRangeWithColor(ws2812Color color, uint8_t from, uint8_t to);
	//   void setLedBacklighCleaned(void);

	void setLedAllCleaned(void);

	BaseType_t sendDataToI2cTransmitQueueLeds();


protected:
	enum ledEnum {
		sourceLed, equaliserLed, errorLed //,
	//backlightLeds
	};
	void setLedBlinking(ledEnum whichLed, ws2812Color primary,
			ws2812Color secondary);
	void setLedWithColor(ledEnum whichLed, ws2812Color color);
	void setLedCleaned(ledEnum whichLed);

private:

	hmiLeds *pLeds;
	hmiLeds Leds;
	void setLedColors(ledEnum whichLed, ws2812Color primary,
			ws2812Color secondary);
	i2cQueue4DynamicData *pI2C_MasterTransmitToSlave_DataQueue;

};
#endif /* LEDSCONTROLLER_H_ */
