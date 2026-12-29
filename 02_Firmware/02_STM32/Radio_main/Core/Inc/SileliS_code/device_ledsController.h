/*
 * ledsController.h
 *
 *  Created on: May 14, 2025
 *      Author: dbank
 */
#ifndef LEDSCONTROLLER_H_
#define LEDSCONTROLLER_H_

#include <SileliS_code/enums_structs/device_ledsController_enums_structs.h>
																		//typy klasy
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
#define COLOR_RED_GREEN 		{128, 128, 0}							//żółty
#define COLOR_RED_BLUE 		{128, 0, 128}								//magenta
#define COLOR_GREEN_BLUE 		{0, 128, 128}							//cyjan
#define COLOR_RED_GREEN_BLUE 	{128, 128, 128}							//biały (= COLOR_WHITE)
#define COLOR_ORANGE 			{128, 48, 0}							//pomarańczowy
#define COLOR_GREEN_DARK		{0, 48, 0}								//ciemniejszy zielony - odcień dobrać na płytce

//STAN ŹRÓDŁA na diodzie statusu (led3, errorLed): jeden kolor = świeci ciągle, dwa kolory (primary, secondary) = miga;
//użycie w funkcji led3 urządzenia: pHmiLeds->setLed(ledsController::errorLed, COLOR_MEDIA_CONNECTED); + sendDataToI2cTransmitQueueLeds();
//wersję setLed() wybiera kompilator po liczbie kolorów w makrze; kolejne stany dopisywać tutaj (radio w projektowaniu)
#define COLOR_MEDIA_NOT_CONNECTED	COLOR_RED, COLOR_GREEN				//miga czerwony / zielony - BT: brak połączenia z telefonem
#define COLOR_MEDIA_CONNECTED		COLOR_GREEN							//zielony ciągły - BT: telefon połączony, SD/USB: są pliki audio
#define COLOR_MEDIA_NOT_INSERTED	COLOR_RED							//czerwony ciągły - SD/USB: brak nośnika
#define COLOR_MEDIA_SCANNING		COLOR_GREEN, COLOR_ORANGE			//miga zielony / pomarańczowy - SD/USB: nośnik wykryty, montowanie / skan w
																		//toku
#define COLOR_MEDIA_NO_AUDIO_FILE	COLOR_MEDIA_NOT_CONNECTED			//ten sam kolor co COLOR_MEDIA_NOT_CONNECTED - SD/USB: nośnik bez plików audio
#define COLOR_MEDIA_ERROR			COLOR_MEDIA_NOT_CONNECTED			//SD/USB: błąd nośnika albo grania; własna nazwa, żeby zmienić kolor błędu
																		//tylko tutaj
#define COLOR_MEDIA_CONNECTED_RANDOM	COLOR_GREEN, COLOR_GREEN_DARK	//miga dwoma odcieniami zieleni - SD/USB: gotowe do grania, kolejność losowa

//Enumy i struktury: device_ledsController_enums_structs.h - są częścią klasy.
class ledsController : public ledsControllerTypes {
public:

	ledsController(i2cQueue4DynamicData *MasterTransmitToSlave_DataQueue);
	virtual ~ledsController();

	//errorLed (led3): wołać TYLKO z xxx_Led3Refresh() urządzenia (task menu), tuż przed sendDataToI2cTransmitQueueLeds();
	//inne taski / parser: zapis stanu swojego urządzenia + parserFunction::led3RefreshToRadioMenu(swój enum) - inaczej kolor obcego urządzenia trafi
	//na diodę bieżącego
	void setLed(ledEnum whichLed, ws2812Color color);					//świeci ciągle; COLOR_BLACK = zgaszona
	void setLed(ledEnum whichLed, ws2812Color primary, ws2812Color secondary);
																		//miga dwoma kolorami

	//   void setLedBacklightAllBlinking(ws2812Color primary, ws2812Color secondary);
	//   void setLedBacklightAllWithColor(ws2812Color color);
	//   void setLedBacklightInRangeBlinking(ws2812Color primary, ws2812Color secondary, uint8_t from, uint8_t to);
	//   void setLedBacklightInRangeWithColor(ws2812Color color, uint8_t from, uint8_t to);
	//   void setLedBacklighCleaned(void);

	void setLedAllCleaned(void);

	BaseType_t sendDataToI2cTransmitQueueLeds();

private:

	hmiLeds *pLeds;
	hmiLeds Leds;
	i2cQueue4DynamicData *pI2C_MasterTransmitToSlave_DataQueue;

};
#endif /* LEDSCONTROLLER_H_ */
