/*
 * device_sd.h
 *
 *  Created on: Dec 29, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_SD_H_
#define INC_SILELIS_CODE_DEVICE_SD_H_

#include <SileliS_code/device_fatfs.h>	//fatfsMedia - klasa bazowa

class sdCardMedia : public fatfsMedia {
public:
	sdCardMedia(void);
	bool isMediaPresent(void) override;	//komendy SD (BSP_SD_Init / CMD13), bez pinu detekcji + eliminacja drgań
private:
	static const uint8_t debounceSamples = MEDIA_DETECT_DEBOUNCE_MS / MEDIA_DETECT_PERIOD_MS;	//tyle kolejnych jednakowych odczytów zmienia stan (500 / 250 = 2)
	static_assert(debounceSamples >= 1, "MEDIA_DETECT_DEBOUNCE_MS musi byc >= MEDIA_DETECT_PERIOD_MS");
	bool stablePresent = false;
	uint8_t changeCounter = 0;
};

#endif /* INC_SILELIS_CODE_DEVICE_SD_H_ */
