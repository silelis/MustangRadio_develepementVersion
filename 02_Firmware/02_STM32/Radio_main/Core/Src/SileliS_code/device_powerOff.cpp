/*
 * device_powerOff.cpp
 *
 * Procedura wyłączenia radia po stronie STM32 (opis sprzętu:
 * device_powerOff.h).
 */
#include <SileliS_code/device_powerOff.h>
#include <SileliS_code/menu_radioMenu.h>
#include "myPrintfTask/myPrintfTask.h"
#include <SileliS_code/comunication_i2cEngine.h>	//i2cMaster - kolejka TX i mutex szyny (koniec wysyłki przed wyłączeniem)
#include "SileliS_code/tasksFunctions.h"	//isEsp32LinkUp() - dane do NVS ESP32 tylko przy łączu UP
#include "main.h"			//PS_Sust_STM32_Pin / _GPIO_Port (CubeMX)
#include "hwConfigFile.h"	//POWER_OFF_TX_EMPTY_TIMEOUT_MS, POWER_OFF_FLUSH_DELAY_MS

extern myPrintfTask *pPrintf;
extern i2cMaster *pi2cMaster;	//tasksFunctions.cpp - kolejka TX i mutex szyny I2C (koniec wysyłki przed wyłączeniem)

static volatile TickType_t powerOffRequestTick = 0;	//C2: kiedy zlecono wyłączenie
static volatile bool powerOffDeadlineActive = false;	//C2: trwa odliczanie POWER_OFF_DEADLINE_MS; ustawia parser / i2cLink, kasuje menu / i2cLink
static volatile bool powerOffInProgress = false;	//ustawiana na początku radioPowerOff() (task menu), czytana przez task parsera - volatile, zapis jednego bool jest atomowy

/********************************************************************
 * @brief  Czy trwa procedura power off
 *
 * Od początku radioPowerOff() task menu nie wraca już do kolejki
 * klawiszy - parser odrzuca wtedy klawisze z ESP32 i klawisz wirtualny
 * ESP32_LINK_RESTORED_VIRTUAL_KEYBOARD od razu, zamiast czekać do 700 ms na miejsce w
 * pełnej kolejce menu (task parsera obsługuje też KEEPALIVE_ACK).
 *
 * @param  NONE
 *
 * @return [bool] true - power off w toku
 *
 * @note   pData odrzuconych ramek klawiatury zwalnia task parsera
 * 			(i2cMasterParseReceivedData) po powrocie, jak każdą ramkę.
 *******************************************************************/
bool isRadioPowerOffInProgress(void) {
	return powerOffInProgress;
}

/********************************************************************
 * @brief  C2: początek odliczania do wyłączenia z pominięciem menu
 *
 * PO CO: radioPowerOff() wykonuje task menu. Gdy menu stoi (np. czeka na
 * zawieszony task odtwarzacza), długi POWER nic by nie dał, a zasilania
 * nie da się wyłączyć inaczej.
 *
 * KTO WOŁA: parser ramek klawiatury (długi POWER), task i2cLink (30 s
 * bez łącza, Release). Kolejne wywołanie nie przesuwa terminu.
 *
 * @param  NONE
 *
 * @return NONE
 *******************************************************************/
void radioPowerOffDeadlineStart(void) {
	if (!powerOffDeadlineActive) {
		powerOffRequestTick = xTaskGetTickCount();	//przed flagą - i2cLink nie może zobaczyć starego czasu
		powerOffDeadlineActive = true;
	}
}

/********************************************************************
 * @brief  C2: po POWER_OFF_DEADLINE_MS wyłącza zasilanie bez menu
 *
 * Bez DestroyInit i bez zapisu czegokolwiek - menu już nie odpowiada.
 * Zasilanie z USB: PA0 wraca na Low, jak w radioPowerOff() krok 4.
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Task i2cLink, co I2C_LINK_SYNC_PERIOD_MS.
 *******************************************************************/
void radioPowerOffDeadlineCheck(void) {
	if (!powerOffDeadlineActive || ((xTaskGetTickCount() - powerOffRequestTick) < pdMS_TO_TICKS(POWER_OFF_DEADLINE_MS))) {
		return;
	}
	pPrintf->feedPrintf("Power off: menu did not finish in %u ms - PA0 (PS_Sust_STM32) = High.", (unsigned int) POWER_OFF_DEADLINE_MS);
	vTaskDelay(pdMS_TO_TICKS(50));	//log przed zanikiem zasilania
	HAL_GPIO_WritePin(PS_Sust_STM32_GPIO_Port, PS_Sust_STM32_Pin, GPIO_PIN_SET);
	vTaskDelay(pdMS_TO_TICKS(POWER_OFF_GPIO_RELEASE_MS));	//normalnie zasilanie znika tutaj
	HAL_GPIO_WritePin(PS_Sust_STM32_GPIO_Port, PS_Sust_STM32_Pin, GPIO_PIN_RESET);
	powerOffDeadlineActive = false;
	pPrintf->feedPrintf("Power off: power still on (USB / debugger supply?) - PA0 = Low.");
}

/********************************************************************
 * @brief  Wyłączenie radia (procedura power off STM32)
 *
 * Kolejność (ustalenia użytkownika 2026-12-06/07):
 * 0. Flaga "power off w toku" (parser odrzuca nowe klawisze) i
 *    wyczyszczenie kolejki klawiszy menu.
 * 1. Wyjście z bieżącego menu: w peryferiach - natychmiastowy timeout
 *    peryferiów (menuFunction_returnForEqualizerMenu: DestroyInit
 *    peryferium, powrót do listy audio, ReturnInit audio, zawieszenie
 *    taska timeoutu - pod jego mutexem); w menu audio nic nie robi.
 *    Potem DestroyInit bieżącego urządzenia audio.
 * 2. Przy łączu z ESP32 UP: zapis danych w NVS ESP32 (todo); czekanie
 *    na pustą kolejkę TX I2C (max POWER_OFF_TX_EMPTY_TIMEOUT_MS) i koniec
 *    bieżącej transmisji (mutex szyny), potem POWER_OFF_FLUSH_DELAY_MS
 *    na przetworzenie ostatniej ramki przez ESP32 i logi.
 * 3. PA0 (PS_Sust_STM32) = High -> przekaźnik K1 puszcza, radio gaśnie.
 * 4. Gdy zasilanie nie zniknie (+3V3 z USB: COM ESP32 / ST-Link) - po
 *    POWER_OFF_GPIO_RELEASE_MS PA0 wraca na Low (Power ON znowu działa),
 *    Init bieżącego urządzenia audio i powrót do menu.
 *
 * @param  [pMenu] [radioMenu*] menu radia (friend - prywatne listy i metody)
 * @param  [reason] [const char*] przyczyna (do logu), np. "POWER long press"
 *
 * @return NONE - wraca tylko, gdy zasilanie nie zniknęło (USB)
 *
 * @note   Wołać TYLKO z taska menu (manageRadioButtonsAndMenu): stan
 * 			menu zmienia wyłącznie on, więc listy bez mutexu. Inne taski
 * 			(np. nadzór łącza w S4c) - przez klawisz wirtualny do kolejki
 * 			menu, jak ESP32_LINK_RESTORED_VIRTUAL_KEYBOARD.
 * @note   pData: funkcja nic nie alokuje; ramki z DestroyInit / ReturnInit
 * 			alokują urządzenia, zwalnia task TX (przy łączu DOWN - bramka
 * 			wysyłki, od razu). Kolejka klawiszy menu trzyma kopie
 * 			keyboardUnion (bez pData) - xQueueReset nic nie gubi.
 *******************************************************************/
void radioPowerOff(radioMenu *pMenu, const char *reason) {
	//--- 0. Klawisze -------------------------------------------------
	//Najpierw flaga, potem czyszczenie - po wyczyszczeniu parser nic
	//nowego już nie włoży (najwyżej klawisz wkładany w tej samej chwili,
	//który i tak nie zostanie wykonany).
	powerOffInProgress = true;	//od teraz parser odrzuca klawisze (menu ich już nie obsłuży)
	xQueueReset(pMenu->queueRadioMenuKbrd);	//klawisze czekające w kolejce menu - już nie zostaną wykonane (kopie keyboardUnion, bez pData - nic do zwalniania)
	pPrintf->feedPrintf("Power off: %s.", reason);

	//--- 1. Wyjście z bieżącego menu ---------------------------------
	//Peryferia: natychmiastowy timeout - ta sama ścieżka co po upływie
	//czasu bezczynności (DestroyInit peryferium, lista audio, ReturnInit
	//audio, zawieszenie taska timeoutu pod jego mutexem). Funkcja sama
	//sprawdza, czy jesteśmy w peryferiach - w menu audio nic nie robi.
	pMenu->menuFunction_returnForEqualizerMenu();
	//Bieżące urządzenie audio - zawsze (w peryferiach działało w tle).
	pMenu->audioDevices->execCurrentDestroyInit(pMenu);

	//--- 2. Dane do ESP32 i zakończenie wysyłki I2C ------------------
	if (isEsp32LinkUp()) {
		//todo: przesłanie danych do zapisu w NVS ESP32 (komenda do ustalenia).
		//todo: detekcja, że ESP32 zapisał NVS (potwierdzenie od ESP32).
	}
	//Łącze DOWN: zapis NVS pominięty - ESP32 i tak go nie odbierze.

	//2a. Czekanie, aż task TX wyśle wszystkie ramki z kolejki (DestroyInit:
	//    diody, BT off). Przy łączu DOWN kolejka opróżnia się od razu -
	//    ramki odpadają na bramce wysyłki (masterTransmitData).
	//    Limit POWER_OFF_TX_EMPTY_TIMEOUT_MS - radio ma się wyłączyć
	//    nawet przy zawieszonej wysyłce.
	TickType_t waitStartTick = xTaskGetTickCount();
	while ((pi2cMaster->getTransmitQueue()->QueueMessagesWaiting() != 0)
			&& ((xTaskGetTickCount() - waitStartTick) < pdMS_TO_TICKS(POWER_OFF_TX_EMPTY_TIMEOUT_MS))) {
		vTaskDelay(pdMS_TO_TICKS(10));
	}
	if (pi2cMaster->getTransmitQueue()->QueueMessagesWaiting() != 0) {
		pPrintf->feedPrintf("Power off: I2C TX queue not empty after %u ms - power off anyway.",
				(unsigned int) POWER_OFF_TX_EMPTY_TIMEOUT_MS);
	}
	//2b. Koniec bieżącej transmisji: task TX trzyma mutex szyny przez całą
	//    transmisję (z przerwą ESP_I2C_BUS_DELAY dla ESP32) - wzięcie i
	//    oddanie mutexu = transmisja zakończona. Okno: task TX zdjął już
	//    ostatnią ramkę z kolejki, ale jeszcze nie wziął mutexu - wtedy ta
	//    ramka pójdzie w trakcie odczekania 2c (~1 ms + ESP_I2C_BUS_DELAY).
	pi2cMaster->i2cMasterMutexTake();
	pi2cMaster->i2cMasterMutexGive();
	//2c. ESP32 przetwarza ostatnią ramkę, task printf wypisuje logi.
	vTaskDelay(pdMS_TO_TICKS(POWER_OFF_FLUSH_DELAY_MS));

	//--- 3. Wyłączenie zasilania -------------------------------------
	pPrintf->feedPrintf("Power off: PA0 (PS_Sust_STM32) = High.");
	vTaskDelay(pdMS_TO_TICKS(50));	//log przed zanikiem zasilania
	HAL_GPIO_WritePin(PS_Sust_STM32_GPIO_Port, PS_Sust_STM32_Pin, GPIO_PIN_SET);
	powerOffDeadlineActive = false;	//C2: menu zdążyło - wyłączenie z taska i2cLink niepotrzebne

	//--- 4. Zasilanie nie zniknęło -----------------------------------
	//+3V3 z USB (COM ESP32 / ST-Link): PA0 wraca na Low, inaczej Power ON
	//nie włączy przekaźnika K1.
	vTaskDelay(pdMS_TO_TICKS(POWER_OFF_GPIO_RELEASE_MS));	//normalnie zasilanie znika tutaj
	HAL_GPIO_WritePin(PS_Sust_STM32_GPIO_Port, PS_Sust_STM32_Pin, GPIO_PIN_RESET);
	pPrintf->feedPrintf("Power off: power still on (USB / debugger supply?) - PA0 = Low, menu continues.");
	powerOffInProgress = false;	//przed Init - inaczej klawisz led3 z Init zostałby odrzucony
	pMenu->audioDevices->execCurrentInit(pMenu);	//Init, nie ReturnInit: DestroyInit usunął obiekt urządzenia (np. BT)
}
