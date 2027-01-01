#pragma once

#include "led_strip.h"
#include "esp_log.h"
#include <string.h> // dla memcmp
#include <stdbool.h> // dla typu bool
//#include "D:\!!!__GitHUB_repositories\MustangRadio_develepementVersion\02_Firmware\03_Common\comunicationStructures.h"
#include "common/comunicationStructures/comunicationStructures.h"
#include "common/i2c_slave_master_queueClass/i2c_slave_master_queueClass.h"


#define LED_DISPLAY_BLINK_TIME_MULTIPLIER	7
#define LED_DISPLAY_BLINK_TIME				100
#define LED_DISPLAY_REFRESH_TIME			1000	//[ms] ponawianie ramki diod świecących ciągle (naprawia przekłamany kolor)
#define LED_STRIP_RESET_TIME_US				300		//[us] cisza po ramce: WS2812B-B potrzebuje > 280 us, biblioteka daje 50 us
class LEDS_BACKLIGHT
{
public:
	LEDS_BACKLIGHT(int gpioNum, uint8_t maxLed, uint8_t audioSourceLedPositionInWire, uint8_t peripherySourceLedPositionInWire, uint8_t errorLedPositionInWire, led_pixel_format_t ledPixelFormat, led_model_t ledModel);
	~LEDS_BACKLIGHT();
	
	esp_err_t ledStripSet_sourceLed(struct ws2812Color colorSet);
	esp_err_t ledStripSet_equaliserLed(struct ws2812Color colorSet);
	esp_err_t ledStripSet_errorLed(struct ws2812Color colorSet);
	esp_err_t ledStripSet_backlightLeds(struct ws2812Color colorSet);
	esp_err_t ledStripRefresh();
	esp_err_t ledStripClearAll();
	bool areEqual(const struct colorSet *ledColors);// struct ws2812Color *color1, const struct ws2812Color *color2)
	
	BaseType_t MutexGive(void);		//mutex taśmy WS2812 (handlerMutex_ledDisplay_Backlight) - Give w tym samym tasku co Take, nie w ISR
	BaseType_t MutexTake(TickType_t xTicksToWait);
	BaseType_t QueueSendDataToLedTask(i2cFrame_transmitQueue * pvItemToQueue);
	BaseType_t QueueReceiveFormI2cParsingTask(i2cFrame_transmitQueue* pvBuffer, TickType_t xTicksToWait);
	void QueueDeleteDataFormI2cParsingTask(i2cFrame_transmitQueue structWithPointer);
	UBaseType_t QueueMessagesWaiting(void);
	
	void blinkTimeMultiplierSetMaxValue(void);
	void blinkTimeDelayLoop();
protected:
	
private:
	const char *TAG = "Led Bglight log:";
	uint8_t maxLed;		//liczba wszystkich diod na taśmie
	uint32_t errorLedAddress;
	uint32_t equaliserLedAddress;
	uint32_t sourceLedAddress;
	led_strip_handle_t ledStrip;
	SemaphoreHandle_t handlerMutex_ledDisplay_Backlight; //mutex synchronizuj�cy wy�wietlanie komunikat�w led�w (source, equaliser, error) i pod�wietlenia (backlight);
	i2cQueue4DynamicData* ParserDataToLedsDataQueue;
	uint8_t blinkTimeMultiplier;
	void blinkTimeMultiplierReset(void);
	void blinkTimeMultiplierIncrement(void);
};