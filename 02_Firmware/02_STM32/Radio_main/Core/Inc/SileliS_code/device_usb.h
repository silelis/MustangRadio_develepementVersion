/*
 * device_usb.h
 *
 *  Created on: Dec 29, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_USB_H_
#define INC_SILELIS_CODE_DEVICE_USB_H_

#include "hwConfigFile.h"				//DMA_NOCACHE
#include <stddef.h>

//Plik dla dwóch języków:
//- C++ (kod radia): klasa usbMedia,
//- C (biblioteka USB, przez usbh_conf.h): pamięć bez cache zamiast malloc.

#ifdef __cplusplus
extern "C" {
#endif
void *usbhMalloc(size_t size);			//pamięć danych pendrive'a w RAM_DMA
void usbhFree(void *pMemory);
#ifdef __cplusplus
}

#include <SileliS_code/device_fatfs.h>	//fatfsMedia - klasa bazowa

class usbMedia : public fatfsMedia {
public:
	usbMedia(void);
	bool isMediaPresent(void) override;	//Appli_state == APPLICATION_READY (pendrive wyenumerowany, klasa MSC gotowa)
	bool lockIo(void) override;			//+ wstrzymanie taska USB Host (nie zwolni danych MSC w trakcie odczytu)
	void unlockIo(void) override;
};

#else
//Biblioteka bierze pamięć przez USBH_malloc = malloc (linia CubeMX w usbh_conf.h, nie da się jej zmienić na stałe), więc malloc / free
//są zamienione tutaj. Tylko w plikach C z usbh_conf.h; kod C++ radia ma zwykły malloc.
#define malloc(size)	usbhMalloc(size)
#define free(pMemory)	usbhFree(pMemory)
#endif

#endif /* INC_SILELIS_CODE_DEVICE_USB_H_ */
