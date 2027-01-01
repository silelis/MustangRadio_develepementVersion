/*
 * radioMenu.cpp
 *
 *  Created on: Aug 25, 2024
 *      Author: dbank
 */

#include <SileliS_code/menu_radioMenu.h>
#include <SileliS_code/menu_radioMenu_audio_fm.h>
#include <SileliS_code/menu_radioMenu_audio_dab.h>
#include <SileliS_code/menu_radioMenu_audio_am.h>
#include <SileliS_code/menu_radioMenu_audio_bluetooth.h>
#include <SileliS_code/menu_radioMenu_audio_usb.h>
#include <SileliS_code/menu_radioMenu_audio_sd.h>
#include <SileliS_code/menu_radioMenu_audio_aux.h>
#include <SileliS_code/menu_radioMenu_periphery_antena.h>
#include <SileliS_code/menu_radioMenu_periphery_treble.h>
#include <SileliS_code/menu_radioMenu_periphery_middle.h>
#include <SileliS_code/menu_radioMenu_periphery_bass.h>
#include <SileliS_code/menu_radioMenu_periphery_subwoofer.h>
#include <SileliS_code/device_powerOff.h>	//radioPowerOff() - długie puszczenie POWER
#include <SileliS_code/menu_radioMenu_periphery_lhBoost.h>
#include <SileliS_code/menu_radioMenu_periphery_leftRight.h>
#include <SileliS_code/menu_radioMenu_periphery_frontRear.h>
#include <SileliS_code/menu_radioMenu_periphery_backlight.h>
#include <SileliS_code/menu_radioMenu_periphery_tipCalibrationLeftRight.h>
//#include "SileliS_code/i2cEngine.h"

extern myPrintfTask *pPrintf;
//extern i2cMaster* pi2cMaster;

//radioMegaStruct radioStruct;
extern radioMegaStruct radioStruct;	//tasksFunctions.cpp - wskaźnik podglądu tablicy klawiszy (pExecutableButtonsArray)

using rdev = radioDeviceEnumToName;	//skrót tylko w tym pliku - rdev::getDeviceEnumAndName(rdev::RADIO_DEVICE_xx)

radioMenu::radioMenu():bindKeyboardToFunction(){
//	keyboardToFunction(radioStruct.control.ExecutableButtonsArray) {
	radioStruct.pExecutableButtonsArray = &ExecutableButtonsArray;	//podgląd tablicy klawiszy w radioStruct (tylko odczyt)

	queueRadioMenuKbrd = nullptr;
	queueRadioMenuKbrd = xQueueCreate(20, sizeof(keyboardUnion));
	configASSERT(queueRadioMenuKbrd);

	this->peripheryDevices = nullptr;
	this->audioDevices = nullptr;
	this->radioMainMenu = nullptr;
	this->curretDevice = nullptr;	//do setCurrentDeviceMenu_audio() brak aktywnej listy - strażniki nullptr w get/set działają od początku

	this->peripheryMenu_TimeoutCounter = 0;
	this->peripheryMenu_TimeoutCounterMutex = NULL;
	this->peripheryMenu_TimeoutCounterMutex = xSemaphoreCreateMutex();	//mutex startuje WOLNY - bez początkowego Give (semafor binarny wymagał Give, bo startuje zajęty)
	configASSERT(this->peripheryMenu_TimeoutCounterMutex);

	this->peripheryMenu_TaskSuspendAllowedMutex = xSemaphoreCreateMutex();	//mutex startuje WOLNY - bez początkowego Give
	configASSERT(this->peripheryMenu_TaskSuspendAllowedMutex);

	this->peripheryMenu_taskHandle = NULL;

	this->createDeviceMenuList_periphery();
	this->createDeviceMenuList_audio();
	this->createDeviceMenuList_mainMenu();

	this->setCurrentDeviceMenu_audio();
	this->switchToAudioDevice(6, true);	//power on: FM (indeks 1), bez DestroyInit - żadne urządzenie nie było jeszcze zainicjalizowane; docelowo zapamiętany indeks; peryferia NIE są inicjowane przy starcie
}

void radioMenu::createDeviceMenuList_audio(void) {

	this->audioDevices = new (std::nothrow) myList(
			&(this->ListHeader_audioDevices),
			rdev::getDeviceEnumAndName(rdev::RADIO_DEVICE_FM));
	assert(this->audioDevices);
	this->audioDevices->bindCurrent(radioMenuAudioFm_Init, radioMenuAudioFm_DestroyInit, radioMenuAudioFm_ReturnInit);	//bindCurrent: zawsze do węzła dodanego przed chwilą (current), nie do głowy listy
	this->audioDevices->addAtEnd(rdev::getDeviceEnumAndName(rdev::RADIO_DEVICE_DAB_PLUS));
	this->audioDevices->bindCurrent(radioMenuAudioDab_Init, radioMenuAudioDab_DestroyInit, radioMenuAudioDab_ReturnInit);
	this->audioDevices->addAtEnd(rdev::getDeviceEnumAndName(rdev::RADIO_DEVICE_AM));
	this->audioDevices->bindCurrent(radioMenuAudioAm_Init, radioMenuAudioAm_DestroyInit, radioMenuAudioAm_ReturnInit);
	this->audioDevices->addAtEnd(rdev::getDeviceEnumAndName(rdev::RADIO_DEVICE_BLUETOOTH));
	this->audioDevices->bindCurrent(radioMenuAudioBluetooth_Init, radioMenuAudioBluetooth_DestroyInit, radioMenuAudioBluetooth_ReturnInit);
	this->audioDevices->addAtEnd(rdev::getDeviceEnumAndName(rdev::RADIO_DEVICE_USB));
	this->audioDevices->bindCurrent(radioMenuAudioUsb_Init, radioMenuAudioUsb_DestroyInit, radioMenuAudioUsb_ReturnInit);
	this->audioDevices->addAtEnd(rdev::getDeviceEnumAndName(rdev::RADIO_DEVICE_SD));
	this->audioDevices->bindCurrent(radioMenuAudioSd_Init, radioMenuAudioSd_DestroyInit, radioMenuAudioSd_ReturnInit);
	this->audioDevices->addAtEnd(rdev::getDeviceEnumAndName(rdev::RADIO_DEVICE_AUX));
	this->audioDevices->bindCurrent(radioMenuAudioAux_Init, radioMenuAudioAux_DestroyInit, radioMenuAudioAux_ReturnInit);
}

void radioMenu::createDeviceMenuList_periphery(void) {

	this->peripheryDevices = new (std::nothrow) myList(
			&(this->ListHeader_peripheryDevices),
			rdev::getDeviceEnumAndName(rdev::RADIO_DEVICE_ANTENA));
	assert(this->peripheryDevices);
	this->peripheryDevices->bindCurrent(radioMenuPeripheryAntena_Init, radioMenuPeripheryAntena_DestroyInit, radioMenuPeripheryAntena_ReturnInit);	//peryferia: ReturnInit = stan w ESP32 (klawisze, stepper, LED) - z Init i po restarcie ESP32; z menu do peryferium się nie wraca
	this->peripheryDevices->addAtEnd(rdev::getDeviceEnumAndName(rdev::RADIO_DEVICE_TREBLE));
	this->peripheryDevices->bindCurrent(radioMenuPeripheryTreble_Init, radioMenuPeripheryTreble_DestroyInit, radioMenuPeripheryTreble_ReturnInit);
	this->peripheryDevices->addAtEnd(rdev::getDeviceEnumAndName(rdev::RADIO_DEVICE_MIDDLE));	//nazwa "Middle" (dawniej literówka "Midle")
	this->peripheryDevices->bindCurrent(radioMenuPeripheryMiddle_Init, radioMenuPeripheryMiddle_DestroyInit, radioMenuPeripheryMiddle_ReturnInit);
	this->peripheryDevices->addAtEnd(rdev::getDeviceEnumAndName(rdev::RADIO_DEVICE_BASS));
	this->peripheryDevices->bindCurrent(radioMenuPeripheryBass_Init, radioMenuPeripheryBass_DestroyInit, radioMenuPeripheryBass_ReturnInit);
	this->peripheryDevices->addAtEnd(rdev::getDeviceEnumAndName(rdev::RADIO_DEVICE_SUBWOOFER));
	this->peripheryDevices->bindCurrent(radioMenuPeripherySubwoofer_Init, radioMenuPeripherySubwoofer_DestroyInit, radioMenuPeripherySubwoofer_ReturnInit);
	this->peripheryDevices->addAtEnd(rdev::getDeviceEnumAndName(rdev::RADIO_DEVICE_LH_BOOST));
	this->peripheryDevices->bindCurrent(radioMenuPeripheryLhBoost_Init, radioMenuPeripheryLhBoost_DestroyInit, radioMenuPeripheryLhBoost_ReturnInit);
	this->peripheryDevices->addAtEnd(rdev::getDeviceEnumAndName(rdev::RADIO_DEVICE_LEFT_RIGHT));
	this->peripheryDevices->bindCurrent(radioMenuPeripheryLeftRight_Init, radioMenuPeripheryLeftRight_DestroyInit, radioMenuPeripheryLeftRight_ReturnInit);
	this->peripheryDevices->addAtEnd(rdev::getDeviceEnumAndName(rdev::RADIO_DEVICE_FRONT_REAR));
	this->peripheryDevices->bindCurrent(radioMenuPeripheryFrontRear_Init, radioMenuPeripheryFrontRear_DestroyInit, radioMenuPeripheryFrontRear_ReturnInit);
	this->peripheryDevices->addAtEnd(rdev::getDeviceEnumAndName(rdev::RADIO_DEVICE_BACKLIGHT));
	this->peripheryDevices->bindCurrent(radioMenuPeripheryBacklight_Init, radioMenuPeripheryBacklight_DestroyInit, radioMenuPeripheryBacklight_ReturnInit);
	this->peripheryDevices->addAtEnd(rdev::getDeviceEnumAndName(rdev::RADIO_DEVICE_TIP_CAL_LEFT));
	this->peripheryDevices->bindCurrent(radioMenuPeripheryTipCalibrationLeft_Init, radioMenuPeripheryTipCalibrationLeft_DestroyInit, radioMenuPeripheryTipCalibrationLeft_ReturnInit);
	this->peripheryDevices->addAtEnd(rdev::getDeviceEnumAndName(rdev::RADIO_DEVICE_TIP_CAL_RIGHT));
	this->peripheryDevices->bindCurrent(radioMenuPeripheryTipCalibrationRight_Init, radioMenuPeripheryTipCalibrationRight_DestroyInit, radioMenuPeripheryTipCalibrationRight_ReturnInit);

	this->peripheryDevices->resetToFirst();
	//this->peripheryDevices->printList();
}

void radioMenu::createDeviceMenuList_mainMenu(void) {

	this->radioMainMenu = new (std::nothrow) myList(
			&(this->ListHeader_mainMenu),
			rdev::getDeviceEnumAndName(rdev::RADIO_DEVICE_MAIN_MENU_ROOT));	//nazwa "MainMenu: " (z ": " - logi "%s switch to ...")
	assert(this->radioMainMenu);

	this->appendButtonArrayWithFunctionPointer( { POWER_ON_OFF_SHORT_PRESS },
			std::bind(&radioMenu::menuFunction_volButShortPressed, this));

	this->appendButtonArrayWithFunctionPointer( { POWER_ON_OFF_LONG_RELEASED },
			std::bind(&radioMenu::menuFunction_volButLongRelease, this));

	this->appendButtonArrayWithFunctionPointer( { EQUALIZER_SHORT_PRESS },
			std::bind(&radioMenu::menuFunction_equButShortPressed, this));

	this->appendButtonArrayWithFunctionPointer( { VOL_INCREMENT },
			std::bind(&radioMenu::menuFunction_volIncrement, this));

	this->appendButtonArrayWithFunctionPointer( { VOL_DECREMENT },
			std::bind(&radioMenu::menuFunction_volDecrement, this));

	this->appendButtonArrayWithFunctionPointer( { RESET_TO_DEFAULT },
			std::bind(&radioMenu::menuFunction_resetToDefaultLongPress, this));


	this->appendButtonArrayWithFunctionPointer( { RETURN_FROM_EQUALIZER_MENU },
			std::bind(&radioMenu::menuFunction_returnForEqualizerMenu, this));

	this->appendButtonArrayWithFunctionPointer( { ESP32_LINK_RESTORED_VIRTUAL_KEYBOARD },	//klawisz WIRTUALNY (HMI_INPUT_VIRTUAL 'N') - wkłada go parser po przejściu łącza z ESP32 w UP; bindowany raz, jak klawisze głównego menu
			std::bind(&radioMenu::menuFunction_esp32LinkRestored, this));

	this->appendButtonArrayWithFunctionPointer( { ESP32_LINK_LOST_POWER_OFF_VIRTUAL_KEYBOARD },	//klawisz WIRTUALNY (S4c) - wkłada go task i2cLink po I2C_LINK_DOWN_TO_POWER_OFF_MS braku łącza (Release); bindowany raz
			std::bind(&radioMenu::menuFunction_esp32LinkLostPowerOff, this));

	this->radioMenuButtonsAssignedInMainMenu= true;
}

/********************************************************************
 * @brief  Wybiera listę urządzeń audio jako aktywną
 * 			(curretDevice = audioDevices).
 *
 * Zmienia tylko to, KTÓRA lista jest obsługiwana przez menu.
 * Nie zmienia bieżącego węzła w liście i nie wywołuje callbacków
 * (Init/DestroyInit/ReturnInit) - to robi wywołujący.
 * Musi być wywołana przed pierwszym użyciem curretDevice
 * (konstruktor) oraz przy każdym powrocie z peryferiów.
 *
 * @return NONE
 *******************************************************************/
void radioMenu::setCurrentDeviceMenu_audio(void) {
	this->curretDevice = this->audioDevices;
}

void radioMenu::setCurrentDeviceMenu_periphery(void) {
	this->curretDevice = this->peripheryDevices;
}

BaseType_t radioMenu::queueRadioMenuKbrdSend(const void *kbrdUnionSend, TickType_t timeout) {
	return xQueueSend(this->queueRadioMenuKbrd, kbrdUnionSend, timeout);
}

BaseType_t radioMenu::queueRadioMenuKbrdReceive(
		keyboardUnion *kbrdUnionReceived) {
	BaseType_t retVal = xQueueReceive(this->queueRadioMenuKbrd,
			kbrdUnionReceived, portMAX_DELAY);
	this->peripheryMenu_TimeoutCounterReset();
	return retVal;
}

radioMenu::~radioMenu() {
	//vTaskDelete(this->taskHandle_manageTheRadioManue);
	vQueueDelete(queueRadioMenuKbrd);
	xSemaphoreTake(this->peripheryMenu_TimeoutCounterMutex, portMAX_DELAY);
	vSemaphoreDelete(this->peripheryMenu_TimeoutCounterMutex);
	xSemaphoreTake(this->peripheryMenu_TaskSuspendAllowedMutex,
			portMAX_DELAY);
	vSemaphoreDelete(this->peripheryMenu_TaskSuspendAllowedMutex);

	vTaskDelete(this->peripheryMenu_taskHandle);

	this->radioMainMenu->deleteList();		//usuwa wszystkie węzły listy (obiekty z new, nie new[]) - samo delete usunęłoby tylko pierwszy węzeł
	this->audioDevices->deleteList();
	this->peripheryDevices->deleteList();
	this->radioMainMenu = nullptr;			//wskaźniki wskazywały na usunięte głowy list
	this->audioDevices = nullptr;
	this->peripheryDevices = nullptr;

	//memset(&(this->ListHeader_audioDevices),0,sizeof(ListHeader));
	//memset(&(this->ListHeader_peripheryDevices),0,sizeof(ListHeader));
	//memset(&(this->ListHeader_mainMenu),0,sizeof(ListHeader));
	this->curretDevice = nullptr;

	//this->curretDevice->getCurrentNodeTag()
}

const char* radioMenu::getCurrentNodeTag()/* const*/{
	return (const char*) this->curretDevice->getCurrentNodeTag();
}

/********************************************************************
 * @brief  Zwraca pozycję w menu bieżącego węzła AKTYWNEJ listy
 * 			(curretDevice: audio albo peryferia).
 *
 * Pozycja = myList::index (1 = pierwszy węzeł listy, kolejność addAtEnd),
 * NIE enum urządzenia radioDeviceEnumToName::radioDevice_t (stała
 * tożsamość urządzenia). Ta sama liczba znaczy co innego w liście
 * audio i w liście peryferiów.
 *
 * @return [uint8_t] pozycja węzła w menu (od 1); 0 - brak aktywnej listy
 * 			lub lista pusta
 *
 * @note   Dziś nieużywana (brak wywołań).
 *******************************************************************/
uint8_t radioMenu::getCurrentInMenuNodeIndex()/* const*/{
	if (this->curretDevice == nullptr) return 0;	//brak aktywnej listy (np. po destruktorze)
	return this->curretDevice->getCurrentNodeIndex();
}

/********************************************************************
 * @brief  Zwraca enum i nazwę bieżącego węzła AKTYWNEJ listy
 * 			(curretDevice: audio albo peryferia).
 *
 * PO CO: guard w parserFunction::led3RefreshToRadioMenu() - zgłoszenie
 * led3 od urządzenia, które nie jest bieżącym węzłem menu (np. BT lub
 * włożony pendrive, gdy gra FM albo otwarte są peryferia), jest
 * pomijane; porównanie enumów (liczb), nie napisów.
 *
 * @return [radioDeviceNameEnum_t] {enumVal, pName} bieżącego węzła
 * 			(przez wartość, 8 B); brak aktywnej listy -
 * 			{RADIO_DEVICE_NONE, "no menu"}; pusta lista -
 * 			{RADIO_DEVICE_NONE, "no node"} (myList)
 *
 * @note   Odczyt z INNEGO tasku (parser BT, mediaDetect) BEZ blokady -
 * 			świadomie (decyzja 2026-12-22):
 * 			- węzły list są trwałe (tworzone raz w konstruktorze, nie
 * 			  kasowane w trakcie pracy), odczyt wskaźnika 32 bit na M7
 * 			  atomowy - nigdy wskaźnik na zwolnioną pamięć;
 * 			- mI_Device węzła nie zmienia się po utworzeniu;
 * 			- odczyt w trakcie przełączania urządzenia daje stare albo
 * 			  nowe urządzenie - oba nieszkodliwe: zbędny klawisz led3 =
 * 			  funkcja led3 bieżącego urządzenia przelicza diodę ze swojego
 * 			  stanu; pominięty = nowe urządzenie ustawia led3 samo
 * 			  (Init -> ReturnInit -> led3RefreshToRadioMenu()).
 * 			Mutex niepotrzebny (i groźny: ReturnInit woła led3Refresh -
 * 			zakleszczenie, blokowanie parsera I2C podczas Init).
 * @note   curretDevice czytany RAZ do zmiennej lokalnej - jedna wartość
 * 			do sprawdzenia nullptr i do odczytu węzła.
 *******************************************************************/
radioDeviceEnumToName::radioDeviceNameEnum_t radioMenu::getCurrentDeviceEnumAndName() {
	myList *pList = this->curretDevice;	//jeden odczyt - task menu może w tym czasie przełączyć listę
	if (pList == nullptr)
		return {radioDeviceEnumToName::RADIO_DEVICE_NONE, "no menu"};	//brak aktywnej listy (np. po destruktorze)
	return pList->getCurrentDeviceEnumAndName();
}

/********************************************************************
 * @brief  Przełącza aktywne urządzenie audio na węzeł o wskazanej
 * 			pozycji w menu: [DestroyInit poprzedniego] ->
 * 			moveToIndex() -> printCurrent() -> Init nowego.
 *
 * inMenuNodeIndex to POZYCJA węzła w liście audioDevices (myList::index,
 * 1 = pierwszy, kolejność addAtEnd w createDeviceMenuList_audio()),
 * NIE enum urządzenia radioDeviceEnumToName::radioDevice_t (stała
 * tożsamość, np. RADIO_DEVICE_USB = 1004). Zmiana kolejności węzłów
 * zmienia pozycję urządzenia, enum zostaje ten sam.
 *
 * Działa TYLKO gdy radio jest w trybie sterowania audio
 * (curretDevice == audioDevices). W innym trybie (peryferia), gdy
 * lista audio nie istnieje lub jest pusta - nic nie zmienia,
 * wypisuje komunikat i zwraca false.
 *
 * @param  [inMenuNodeIndex] [uint8_t] pozycja urządzenia w menu audio (od 1);
 * 			0 -> pierwsze, indeks > liczby urządzeń -> ostatnie
 * @param  [noNodeInitialised] [bool] true - żadne urządzenie audio
 * 			nie było jeszcze zainicjalizowane, pomija DestroyInit
 * 			poprzedniego (TYLKO raz, w konstruktorze);
 * 			false (domyślnie) - normalne przełączenie z DestroyInit
 * 			aktualnie używanego urządzenia.
 * 			Jeśli wskazane urządzenie już gra - nic nie robi (bez
 * 			DestroyInit/Init, bez przerwy w graniu) i zwraca true.
 * 			Dotyczy to też indeksu poprawionego do zakresu, np. gra
 * 			ostatnie urządzenie (Aux, 7) i podano 255 -> 255 zostaje
 * 			zamienione na 7 -> to samo urządzenie -> nic nie robi.
 *
 * @return [bool] true - przełączono lub to samo urządzenie;
 * 			false - nie tryb audio / brak urządzeń
 *
 * @note   private: wywoływać z tasku radioMenu (konstruktor, obsługa
 * 			klawiszy) - callbacki urządzeń nie są chronione przed
 * 			równoległym wywołaniem z innego tasku.
 *******************************************************************/
bool radioMenu::switchToAudioDevice(uint8_t inMenuNodeIndex, bool noNodeInitialised) {
	if (this->audioDevices == nullptr || this->curretDevice != this->audioDevices) {	//nie jesteśmy w trybie audio - nic nie zmieniamy
		pPrintf->feedPrintf("%sswitchToAudioDevice(%d): not in audio mode.", this->TAG, inMenuNodeIndex);
		return false;
	}
	uint8_t nodeCount = this->audioDevices->getNodeCount();
	if (nodeCount == 0) {	//pusta lista - execCurrentInit() odwołałby się do nullptr
		pPrintf->feedPrintf("%sswitchToAudioDevice(%d): no audio devices.", this->TAG, inMenuNodeIndex);
		return false;
	}
	if (inMenuNodeIndex == 0) inMenuNodeIndex = 1;							//0 -> pierwsze urządzenie
	else if (inMenuNodeIndex > nodeCount) inMenuNodeIndex = nodeCount;		//za duży -> ostatnie urządzenie

	if (!noNodeInitialised) {
		if (inMenuNodeIndex == this->audioDevices->getCurrentNodeIndex()) return true;	//to samo urządzenie - nic nie robimy
		this->buildExecutableButtonsArrayEmpty();				//klawisze poprzedniego urządzenia odpięte (zostają globalne) - nowe wiąże swoje w ReturnInit
		this->audioDevices->execCurrentDestroyInit(this);		//deinit poprzedniego urządzenia
	}
	this->audioDevices->moveToIndex(inMenuNodeIndex);
	this->audioDevices->printCurrent();
	this->audioDevices->execCurrentInit(this);					//init nowego urządzenia
	return true;
}

void radioMenu::menuFunction_equButShortPressed(void) {
	if (this->curretDevice != this->peripheryDevices) {
		//printf("%s switch to peripheryDevices.\r\n", this->radioMainMenu->getCurrentNodeTag());
		pPrintf->feedPrintf("%s switch to peripheryDevices.",
				this->radioMainMenu->getCurrentNodeTag());
		this->setCurrentDeviceMenu_periphery();
		this->curretDevice->printCurrent();
		this->buildExecutableButtonsArrayEmpty();	//klawisze audio odpięte - w korektorze nie sterują muzyką; przywraca je ReturnInit audio
		this->peripheryDevices->execCurrentInit(this);	//wejście do peryferiów: Init bieżącego (pierwszego) peryferium; DestroyInit audio NIE jest wykonywany - urządzenie audio działa dalej w tle
		this->peripheryMenu_TimeoutCounterReset();
		vTaskResume(this->peripheryMenu_taskHandle);
	} else {
		this->buildExecutableButtonsArrayEmpty();	//klawisze bieżącego peryferium odpięte (zostają globalne) - następne wiąże swoje w ReturnInit
		this->curretDevice->moveToNextInLoop(this);	//this (radioMenu*) trafia jako context do callbacków DestroyInit/Init - to zwykłe funkcje, bez this nie mają dostępu do radioMenu (klawisze, LED); wcześniej przekazywano NULL
	}

}


void radioMenu::menuFunction_volButLongRelease(void){
	radioPowerOff(this, "POWER long press");	//cała procedura w device_powerOff.cpp; przy poprawnym wyłączeniu nie wraca (zasilanie znika)
}

//C1 (VOL i reset fabryczny zatrzymywały radio): trzy funkcje niżej czekały 2 s i robiły assert(0) - menu stawało, razem z
//klawiszem POWER. Do czasu obsługi TDA7419 i resetu fabrycznego tylko log.
void radioMenu::menuFunction_volIncrement(void){
	pPrintf->feedPrintf("%s Dorobic zwiekszenie glosnosci.",
			this->radioMainMenu->getCurrentNodeTag());
}

void radioMenu::menuFunction_volDecrement(void){
	pPrintf->feedPrintf("%s Dorobic zmniejszenie glosnosci.",
			this->radioMainMenu->getCurrentNodeTag());
}

void radioMenu:: menuFunction_resetToDefaultLongPress(void){
	pPrintf->feedPrintf("%s Dorobic reset do ustawien fabrycznych",
			this->radioMainMenu->getCurrentNodeTag());
}

//powrót z peryferiów do TEGO SAMEGO urządzenia audio: długie EQ (RETURN_FROM_EQUALIZER_MENU) oraz timeout (task timeoutu wysyła ten sam klawisz do kolejki)
void radioMenu::menuFunction_returnForEqualizerMenu(void) {
	xSemaphoreTake(this->peripheryMenu_TaskSuspendAllowedMutex,	//mutex i suspend taska timeoutu - jak w menuFunction_volButShortPressed(); task timeoutu nigdy nie jest zawieszony z mutexem, więc dawne Give "gdy zawieszony" zbędne (przy mutexie Give nie-właściciela = assert)
			portMAX_DELAY);
	if (this->curretDevice == this->peripheryDevices) {	//strażnik: klawisz mógł czekać w kolejce, a VOL zdążył już wyjść z peryferiów
		pPrintf->feedPrintf("%s return from peripheryDevices to audioDevices.",
				this->radioMainMenu->getCurrentNodeTag());
		this->menuFunction_swithPeripheryDeviceToAudioDevice();	//DestroyInit peryferium + przełączenie na listę audio
		this->audioDevices->execCurrentReturnInit(this);		//ReturnInit TEGO SAMEGO audio (nie było niszczone) - inaczej niż VOL short, który przechodzi do następnego
		vTaskSuspend(this->peripheryMenu_taskHandle);
	}
	xSemaphoreGive(this->peripheryMenu_TaskSuspendAllowedMutex);
}

/********************************************************************
 * @brief  Odtworzenie stanu bieżącego urządzenia w ESP32 po przejściu
 * 			łącza STM32 <-> ESP32 w UP (klawisz wirtualny ESP32_LINK_RESTORED_VIRTUAL_KEYBOARD)
 *
 * Wywoływana przez task menu, gdy z kolejki klawiszy przyjdzie klawisz
 * wirtualny ESP32_LINK_RESTORED_VIRTUAL_KEYBOARD (kod HMI_INPUT_VIRTUAL 'N'). Klawisz
 * wkłada parser STM32 przy każdym przejściu łącza w UP
 * (esp32Link::handleSyncAck): po starcie radia,
 * po restarcie ESP32 lub STM32 i po powrocie łącza po zakłóceniach.
 *
 * Dlaczego ReturnInit, a nie Init: urządzenie po stronie STM32 działa
 * dalej - trzeba tylko od nowa wysłać do ESP32 stan, który ESP32
 * trzyma (diody, silnik, klawisze): ramki wysłane w stanie DOWN
 * zostały odrzucone na bramce, a ESP32 po restarcie nic nie pamięta.
 * ReturnInit bieżącego węzła bieżącej listy (audio albo peryferium -
 * peryferia mają ReturnInit od kroku M1) robi dokładnie to.
 *
 * Dlaczego klawisz wirtualny: stan menu (bieżąca lista, węzeł,
 * Init/DestroyInit/ReturnInit) zmienia wyłącznie task menu, więc
 * ReturnInit nie przeplata się z przełączaniem urządzeń bez żadnego
 * mutexu (ten sam wzorzec co RETURN_FROM_EQUALIZER_MENU z tasku
 * timeoutu). Opis całego mechanizmu łącza: comunicationLink.h.
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Kontekst: task menu (manageRadioButtonsAndMenu). Ramki
 * 			ReturnInit (diody) idą przez kolejkę TX jak przy zwykłej
 * 			zmianie urządzenia. Bindowana raz w konstruktorze radioMenu
 * 			(klawisz głównego menu, pozycja tablicy nie jest czyszczona).
 *******************************************************************/
void radioMenu::menuFunction_esp32LinkRestored(void) {
	pPrintf->feedPrintf("%s ESP32 link UP - ReturnInit of current device.", this->TAG);
	this->curretDevice->execCurrentReturnInit(this);
}

/********************************************************************
 * @brief  S4c: power off radia po zbyt długim braku łącza z ESP32
 * 			(klawisz wirtualny ESP32_LINK_LOST_POWER_OFF_VIRTUAL_KEYBOARD)
 *
 * Klawisz wkłada task i2cLink (esp32Link::checkDownTooLong, tylko
 * wersja Release), gdy łącze z ESP32 jest DOWN nieprzerwanie dłużej
 * niż I2C_LINK_DOWN_TO_POWER_OFF_MS (ESP32 zawieszony / odłączony).
 * Wykonanie w tasku menu - jak każdy klawisz - ta sama procedura co
 * długie POWER (radioPowerOff, device_powerOff.cpp); przy łączu DOWN
 * zapis NVS jest pomijany.
 *
 * @param  NONE
 *
 * @return NONE - przy działającym sprzęcie nie wraca (zasilanie znika)
 *
 * @note   Kontekst: task menu. Bindowana raz w konstruktorze radioMenu.
 *******************************************************************/
void radioMenu::menuFunction_esp32LinkLostPowerOff(void) {
	radioPowerOff(this, "ESP32 link DOWN too long");
}

void radioMenu::menuFunction_volButShortPressed(void) {
	xSemaphoreTake(this->peripheryMenu_TaskSuspendAllowedMutex,	//jak w menuFunction_returnForEqualizerMenu()
			portMAX_DELAY);
	if (this->curretDevice != this->audioDevices) {
		//this->peripheryDevices->mI_executeDestroyInit();
		this->menuFunction_swithPeripheryDeviceToAudioDevice();	//DestroyInit peryferium, BEZ ReturnInit audio - za chwilę moveToNextInLoop() (linia 256) zrobi DestroyInit bieżącego audio i Init następnego
		vTaskSuspend(this->peripheryMenu_taskHandle);
	}
	xSemaphoreGive(this->peripheryMenu_TaskSuspendAllowedMutex);
	//printf("%s switch to next audioDevices.\r\n", this->radioMainMenu->getCurrentNodeTag());
	pPrintf->feedPrintf("%s switch to next audioDevices.",
			this->radioMainMenu->getCurrentNodeTag());
	this->buildExecutableButtonsArrayEmpty();	//klawisze bieżącego audio odpięte (zostają globalne) - następne audio wiąże swoje w ReturnInit
	this->curretDevice->moveToNextInLoop(this);	//this (radioMenu*) jako context dla callbacków - jak w menuFunction_equButShortPressed()
}

void radioMenu::menuFunction_swithPeripheryDeviceToAudioDevice(void) {
	//printf("%s switch from peripheryDevices to audioDevices.\r\n", this->radioMainMenu->getCurrentNodeTag());
	pPrintf->feedPrintf("%s switch from peripheryDevices to audioDevices.",
			this->radioMainMenu->getCurrentNodeTag());
	this->peripheryDevices->execCurrentDestroyInit(this);	//wyjście z peryferiów: DestroyInit BIEŻĄCEGO peryferium - musi być PRZED resetToFirst(), potem current = pierwsze peryferium
	this->buildExecutableButtonsArrayEmpty();	//klawisze peryferium odpięte (zostają globalne): powrót po timeout / długim EQ - ReturnInit audio wiąże klawisze audio od nowa; VOL - Init następnego audio
	this->peripheryDevices->resetToFirst();
	this->setCurrentDeviceMenu_audio();
	this->curretDevice->printCurrent();
	//ReturnInit audio NIE tutaj: VOL short (menuFunction_volButShortPressed) przechodzi dalej do następnego audio (moveToNextInLoop),
	//ReturnInit wykonuje tylko powrót po timeout / długim EQ (menuFunction_returnForEqualizerMenu)
}

uint8_t radioMenu::peripheryMenu_TimeoutCounterIncrement(void) {
	if (xSemaphoreTake(this->peripheryMenu_TimeoutCounterMutex,
			portMAX_DELAY) == pdTRUE) {
		uint8_t retVal = this->peripheryMenu_TimeoutCounter++;
		xSemaphoreGive(this->peripheryMenu_TimeoutCounterMutex);
		return retVal;
	}
	return this->peripheryMenu_TimeoutCounter;
}

void radioMenu::peripheryMenu_TimeoutCounterReset(void) {
	if (xSemaphoreTake(this->peripheryMenu_TimeoutCounterMutex,
			portMAX_DELAY) == pdTRUE) {
		this->peripheryMenu_TimeoutCounter = 0;
		xSemaphoreGive(this->peripheryMenu_TimeoutCounterMutex);
	}
}
