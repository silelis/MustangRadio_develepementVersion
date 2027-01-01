/*
 * device_usb.cpp
 *
 *  Created on: Dec 29, 2026
 *      Author: dbank
 */

#include <SileliS_code/device_usb.h>
#include "usbh_msc.h"	//MSC_HandleTypeDef

extern "C" ApplicationTypeDef Appli_state;	//usb_host.c - stan hosta USB (ustawiany w USBH_UserProcess, task USB); brak deklaracji w usb_host.h
extern USBH_HandleTypeDef hUsbHostHS;	//usb_host.c - uchwyt hosta USB (task USB: pole thread)

DMA_NOCACHE static MSC_HandleTypeDef usbhMscMemory;	//polecenia i odpowiedzi pendrive'a; BEZ CACHE: DMA USB pisze i czyta RAM - z cache stara odpowiedź

/********************************************************************
 * @brief  Konstruktor nośnika USB (pendrive, USB Host MSC)
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Obiekt static w initTaskFunctions() - jeden na radio.
 *******************************************************************/
usbMedia::usbMedia(void) :
		fatfsMedia(MEDIA_USB, "USB", USBHPath) {
}

/********************************************************************
 * @brief  Obecność pendrive'a
 *
 * @param  NONE
 *
 * @return [bool]
 * @retval [true] Appli_state == APPLICATION_READY (pendrive
 * 			wyenumerowany, klasa MSC gotowa do montowania)
 * @retval [false] brak urządzenia albo enumeracja w toku
 *
 * @note   Appli_state ustawia USBH_UserProcess (usb_host.c, task USB);
 * 			tu tylko odczyt. Bez eliminacji drgań - stos USB sam
 * 			obsługuje podłączanie / odłączanie.
 *******************************************************************/
bool usbMedia::isMediaPresent(void) {
	return (Appli_state == APPLICATION_READY);
}

/********************************************************************
 * @brief  Zajęcie pendrive'a przed FatFs + wstrzymanie taska USB Host
 *
 * PO CO: po wyjęciu pendrive'a task USB zwalnia dane klasy MSC i zeruje
 * pActiveClass, a biblioteka ST używa ich bez sprawdzenia. Gdyby zrobił to
 * w trakcie odczytu - HardFault / uszkodzona sterta. Wstrzymany zrobi to
 * po unlockIo(). Odczyt go nie potrzebuje (działa na przerwaniach USB);
 * wyjęcie kończy odczyt błędem (is_connected = 0 z przerwania).
 *
 * @param  NONE
 *
 * @return [bool]
 * @retval [true] pendrive gotowy, zajęty - po FatFs unlockIo()
 * @retval [false] pendrive wyjęty / niegotowy
 *
 * @note   Wołać z taska o priorytecie niższym niż task USB
 * 			(USBH_PROCESS_PRIO) - wtedy zatrzymujemy go tylko, gdy czeka.
 *******************************************************************/
bool usbMedia::lockIo(void) {
	if ((Appli_state != APPLICATION_READY) || !fatfsMedia::lockIo()) {
		return false;
	}
	vTaskSuspend((TaskHandle_t) hUsbHostHS.thread);
	if ((hUsbHostHS.gState == HOST_CLASS) && (hUsbHostHS.pActiveClass != nullptr)
			&& (hUsbHostHS.pActiveClass->pData != nullptr) && hUsbHostHS.device.is_connected
			//A1 (pendrive z sektorem 4096 B nadpisywał RAM): FatFs ma bufory na sektor 512 B (_MAX_SS) - inny nośnik nieobsługiwany
			&& (static_cast<MSC_HandleTypeDef*>(hUsbHostHS.pActiveClass->pData)->unit[0].capacity.block_size == _MAX_SS)) {
		return true;
	}
	unlockIo();
	return false;
}

/********************************************************************
 * @brief  Wznowienie taska USB Host i zwolnienie pendrive'a
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Z tego samego taska co lockIo().
 *******************************************************************/
void usbMedia::unlockIo(void) {
	vTaskResume((TaskHandle_t) hUsbHostHS.thread);
	fatfsMedia::unlockIo();
}

/********************************************************************
 * @brief  Pamięć danych klasy MSC dla biblioteki USB, zamiast malloc()
 *
 * PO CO: dane czyta i pisze DMA, a sterta będzie w cache. Tu zawsze to
 * samo miejsce w RAM_DMA.
 *
 * KTO WOŁA: USBH_MSC_InterfaceInit() po włożeniu pendrive'a, przez
 * makro malloc z device_usb.h.
 *
 * @param  [size] [size_t] rozmiar [B]
 *
 * @return [void*] pamięć; nullptr - za duży rozmiar (pendrive nie zadziała)
 *
 * @note   Jeden host = jeden pendrive naraz, więc wystarcza jeden blok.
 * 			Zeruje go biblioteka.
 *******************************************************************/
void *usbhMalloc(size_t size) {
	return (size <= sizeof(usbhMscMemory)) ? &usbhMscMemory : nullptr;
}

/********************************************************************
 * @brief  Zwolnienie pamięci z usbhMalloc() - nic nie robi
 *
 * KTO WOŁA: USBH_MSC_InterfaceDeInit() po wyjęciu pendrive'a.
 *
 * @param  [pMemory] [void*] nieużywany (pamięć stała)
 *
 * @return NONE
 *******************************************************************/
void usbhFree(void *pMemory) {
	(void) pMemory;
}
