/*
 * radioMenu.h
 *
 *  Created on: Aug 25, 2024
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_MENU_RADIOMENU_H_
#define INC_SILELIS_CODE_MENU_RADIOMENU_H_
#include <SileliS_code/menu_bindKeyboardToFunction.h>
#include <SileliS_code/menu_myList.h>
#include <SileliS_code/menu_radioMegaStruct.h>
#include "FreeRTOSConfig.h"
#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"
#include "semphr.h"
#include "comunicationStructures.h"
#include <iostream>
#include <functional>

#define EQUALIZER_TIMEOUT_PERIOD 6

class radioMenu: public bindKeyboardToFunction {

public:
	radioMenu();
	virtual ~radioMenu();
	BaseType_t queueRadioMenuKbrdSend(const void *kbrdUnionSend, TickType_t timeout = pdMS_TO_TICKS(700));
																		//domyślnie 700 ms (klawisze wirtualne łącza / powrót z peryferiów - nie mogą
																		//zginąć); parser: krócej, żeby nie blokować łącza
	BaseType_t queueRadioMenuKbrdReceive(keyboardUnion *kbrdUnionReceived);
	const char* getCurrentNodeTag();									// const;
	uint8_t getCurrentInMenuNodeIndex();								// const;	//POZYCJA bieżącego węzła aktywnej listy (audio / peryferia) w
																		// menu - nie enum urządzenia
	radioDeviceEnumToName::radioDeviceNameEnum_t getCurrentDeviceEnumAndName();
																		//enum + nazwa bieżącego węzła aktywnej listy (audio / peryferia); można
																		//czytać z innego tasku (opis: .cpp)

protected:

	void setCurrentDeviceMenu_audio(void);
	void setCurrentDeviceMenu_periphery(void);
private:
	bool switchToAudioDevice(uint8_t inMenuNodeIndex, bool noNodeInitialised = false);
																		//przełącza urządzenie audio wskazane POZYCJĄ w menu (nie enumem urządzenia),
																		//tylko w trybie audio; true - TYLKO raz w konstruktorze (bez DestroyInit)
	const char *TAG = "Main menu log: ";
	QueueHandle_t queueRadioMenuKbrd;									//kolejka, którza pobiera klawisze otrzymane z ESP32 i przekazuje do menuRadio

	ListHeader ListHeader_audioDevices;
	ListHeader ListHeader_peripheryDevices;
	ListHeader ListHeader_mainMenu;

	myList *radioMainMenu;												//zerowe menu/lista radio obsługująca but_ON/OFF,
																		//long_but_ON/OFF,VOL_CW,VOL_CCW,but_EQU,long_but_EQU
	myList *curretDevice;												//wskaźnik do obecnie obsługiwanej przesz menu listy przełącza się pomiędzy
																		//audioDevices i peripheryDevices
	myList *audioDevices;												//lista wszystkich dostępnych menu urządzęń audio
	myList *peripheryDevices;											//lista wszystkich dostępnych do konfiguracji peryferiów

	void createDeviceMenuList_audio(void);
	void createDeviceMenuList_periphery(void);
	void createDeviceMenuList_mainMenu(void);


	void menuFunction_volButShortPressed(void);
	void menuFunction_volButLongRelease(void);
	void menuFunction_equButShortPressed(void);
	void menuFunction_volIncrement(void);
	void menuFunction_volDecrement(void);
	void menuFunction_resetToDefaultLongPress(void);
	void menuFunction_returnForEqualizerMenu(void);
	void menuFunction_esp32LinkRestored(void);							//klawisz wirtualny ESP32_LINK_RESTORED_VIRTUAL_KEYBOARD: łącze z ESP32 UP ->
																		//ReturnInit bieżącego urządzenia (opis w .cpp)
	void menuFunction_esp32LinkLostPowerOff(void);						//klawisz wirtualny ESP32_LINK_LOST_POWER_OFF_VIRTUAL_KEYBOARD (S4c): łącze z
																		//ESP32 DOWN zbyt długo -> radioPowerOff() (opis w .cpp)

	void menuFunction_swithPeripheryDeviceToAudioDevice(void);

	//friend		void manageRadioButtonsAndManue(void* thing);

	uint8_t peripheryMenu_TimeoutCounter;
	SemaphoreHandle_t peripheryMenu_TimeoutCounterMutex;				//mutex chroniący peripheryMenu_TimeoutCounter (task timeoutu: Increment, task
																		//menu: Reset); Take i Give w tym samym tasku, nie w ISR
	SemaphoreHandle_t peripheryMenu_TaskSuspendAllowedMutex;			//mutex: task menu zawiesza task timeoutu (vTaskSuspend) tylko trzymając ten
																		//mutex, task timeoutu trzyma go tylko w swojej sekcji (nigdy nie zawieszony z
																		//mutexem); Take i Give w tym samym tasku, nie w ISR
public:
	TaskHandle_t peripheryMenu_taskHandle;
private:
	uint8_t peripheryMenu_TimeoutCounterIncrement(void);
	void peripheryMenu_TimeoutCounterReset(void);
	friend void peripheryMenuTimeoutFunction(void *thing);
	friend void radioPowerOff(radioMenu *pMenu, const char *reason);	//procedura power off (device_powerOff.cpp): kolejka klawiszy, natychmiastowy
																		//timeout peryferiów i DestroyInit bieżącego audio - prywatne listy i metody
};

#endif /* INC_SILELIS_CODE_MENU_RADIOMENU_H_ */
