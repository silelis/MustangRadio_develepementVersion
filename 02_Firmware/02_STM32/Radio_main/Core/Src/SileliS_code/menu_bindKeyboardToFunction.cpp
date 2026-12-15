/*
 * keyboardToFunction.cpp
 *
 *  Created on: Apr 24, 2025
 *      Author: dbank
 */

#include <SileliS_code/menu_bindKeyboardToFunction.h>

extern myPrintfTask *pPrintf;

_execute_t bindKeyboardToFunction::ExecutableButtonsArray[EXECUTALBE_BUTTONS_ALL_ARRAY_SIZE];	//klawisze fizyczne + wirtualne
//uint8_t bindKeyboardToFunction::ExecutableButtonsArrayRadioMenuArea=0;
bool bindKeyboardToFunction::radioMenuButtonsAssignedInMainMenu=false;

bindKeyboardToFunction::bindKeyboardToFunction() {
	this->buildExecutableButtonsArrayEmpty();
}

/********************************************************************
 * @brief  Buduje / czyści tablicę ExecutableButtonsArray
 *
 * Pierwsze wywołanie (radioMenuButtonsAssignedInMainMenu == false,
 * konstruktor) wypełnia także pozycje klawiszy GLOBALNYCH: głównego
 * menu [0..6] i wirtualnych (bindowane raz w konstruktorze radioMenu).
 * Każde wywołanie zeruje (nullptr) klawisze URZĄDZEŃ [7..25] (EQ +/-,
 * BUT1..BUT5 krótkie / długie / puszczone, kalibracja wskazówki) oraz
 * wirtualny klawisz urządzenia LED3REFRESH_VIRTUAL_KEYBOARD -
 * klawisze globalne zostają.
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   radioMenu woła ją przy każdej zmianie urządzenia (następne
 * 			audio / peryferium, wyjście z peryferiów - timeout, długie
 * 			EQ, VOL; wybór audio po numerze) - nowe urządzenie wiąże swoje
 * 			klawisze w ReturnInit; inaczej klawisz wywołałby funkcję
 * 			poprzedniego urządzenia.
 * @warning Wołać z tasku radioMenu (tablica nie jest chroniona przed
 * 			równoległym dostępem).
 *******************************************************************/
void bindKeyboardToFunction::buildExecutableButtonsArrayEmpty(void) {
	if (this->radioMenuButtonsAssignedInMainMenu==false){
		//--- KLAWISZE FIZYCZNE GŁÓWNEGO MENU [0..6] - bindowane raz w konstruktorze radioMenu, nie czyszczone ---
		this->ExecutableButtonsArray[0] = { POWER_ON_OFF_SHORT_PRESS, nullptr };//poweroff pressed   //std::function<void()>{};
		this->ExecutableButtonsArray[1] = { POWER_ON_OFF_LONG_RELEASED, nullptr };	//long poweroff release
		this->ExecutableButtonsArray[2] = { EQUALIZER_SHORT_PRESS, nullptr };
		this->ExecutableButtonsArray[3] = { VOL_INCREMENT, nullptr };
		this->ExecutableButtonsArray[4] = { VOL_DECREMENT, nullptr };
		this->ExecutableButtonsArray[5] = { RESET_TO_DEFAULT, nullptr };
		this->ExecutableButtonsArray[6] = { RETURN_FROM_EQUALIZER_MENU, nullptr }; //aka. EQUALIZER_LONG_RELEASED
//		this->ExecutableButtonsArrayRadioMenuArea = 7; //to jest zakres klawiszy głownego menu. W tym zakresie bindowanie klawiszy nie powinno być czyszczone.

		//--- KLAWISZE WIRTUALNE [EXECUTALBE_BUTTONS_ARRAY_SIZE + n] (kod HMI_INPUT_VIRTUAL 'N', nie z klawiatury ESP32) ---
		//klawisze całego menu - bindowane raz w konstruktorze radioMenu, dlatego w tym bloku (nie czyszczone); liczba pozycji =
		//EXECUTALBE_BUTTONS_VIRTUAL_KEYBOARD_ARRAY_SIZE (opis i zasady: menu_bindKeyboardToFunction_buttonDefinitions.h)
		this->ExecutableButtonsArray[EXECUTALBE_BUTTONS_ARRAY_SIZE + 0] = { ESP32_LINK_RESTORED_VIRTUAL_KEYBOARD, nullptr };	//łącze z ESP32 UP -> ReturnInit bieżącego urządzenia
		this->ExecutableButtonsArray[EXECUTALBE_BUTTONS_ARRAY_SIZE + 1] = { ESP32_LINK_LOST_POWER_OFF_VIRTUAL_KEYBOARD, nullptr };	//łącze z ESP32 DOWN zbyt długo (S4c, Release) -> radioPowerOff()
		//[EXECUTALBE_BUTTONS_ARRAY_SIZE + 2] LED3REFRESH_VIRTUAL_KEYBOARD - CELOWO NIE TUTAJ, tylko niżej (koniec funkcji): to klawisz
		//URZĄDZENIA (każde urządzenie wiąże własną funkcję led3 w ReturnInit), musi być czyszczony przy każdej zmianie urządzenia;
		//ten blok wykonuje się tylko raz (konstruktor) - tu nigdy nie byłby czyszczony i została by funkcja poprzedniego urządzenia
	}


	this->ExecutableButtonsArray[7] = { EQUALIZER_INCREMENT, nullptr };
	this->ExecutableButtonsArray[8] = { EQUALIZER_DECREMENT, nullptr };

	this->ExecutableButtonsArray[9] = { BUT1_SHORT_PRESS, nullptr };
	this->ExecutableButtonsArray[10] = { BUT1_LONG_PRESS, nullptr };
	this->ExecutableButtonsArray[11] = { BUT1_LONG_RELEASED, nullptr };

	this->ExecutableButtonsArray[12] = { BUT2_SHORT_PRESS, nullptr };
	this->ExecutableButtonsArray[13] = { BUT2_LONG_PRESS, nullptr };
	this->ExecutableButtonsArray[14] = { BUT2_LONG_RELEASED, nullptr };

	this->ExecutableButtonsArray[15] = { BUT3_SHORT_PRESS, nullptr };
	this->ExecutableButtonsArray[16] = { BUT3_LONG_PRESS, nullptr };
	this->ExecutableButtonsArray[17] = { BUT3_LONG_RELEASED, nullptr };

	this->ExecutableButtonsArray[18] = { BUT4_SHORT_PRESS, nullptr };
	this->ExecutableButtonsArray[19] = { BUT4_LONG_PRESS, nullptr };
	this->ExecutableButtonsArray[20] = { BUT4_LONG_RELEASED, nullptr };

	this->ExecutableButtonsArray[21] = { BUT5_SHORT_PRESS, nullptr };
	this->ExecutableButtonsArray[22] = { BUT5_LONG_PRESS, nullptr };
	this->ExecutableButtonsArray[23] = { BUT5_LONG_RELEASED, nullptr };

	this->ExecutableButtonsArray[24] = { TUNE_LEFT_TIP_BOARDER, nullptr };		//aka. BUT1_BUT3_LONG_RELEASED
	this->ExecutableButtonsArray[25] = { TUNE_RIGHT_TIP_BOARDER, nullptr };		//aka. BUT3_BUT5_LONG_RELEASED
	this->ExecutableButtonsArray[EXECUTALBE_BUTTONS_ARRAY_SIZE + 2] = { LED3REFRESH_VIRTUAL_KEYBOARD, nullptr };	//klawisz wirtualny URZĄDZENIA - wiąże ReturnInit każdego urządzenia (funkcja led3), czyszczony przy zmianie urządzenia
}

uint8_t bindKeyboardToFunction::searchButtonSequenceInExecutableButtonsArray(
		keyboardUnion buttonSequence) {
	for (uint8_t i = 0; i < EXECUTALBE_BUTTONS_ALL_ARRAY_SIZE; i++) {	//fizyczne i wirtualne
		if ((this->ExecutableButtonsArray[i].buttonSequence.kbrdValue.input
				== buttonSequence.kbrdValue.input)
				&& (this->ExecutableButtonsArray[i].buttonSequence.kbrdValue.value
						== buttonSequence.kbrdValue.value)) {
			return i;
		}
	}
	return EXECUTALBE_BUTTONS_ALL_ARRAY_SIZE;//jeżeli zwraca warotść równią execFunctionArrySize to znaczy, żę sekwencja klawiszy nie znajduje się w tablicy
}

bool bindKeyboardToFunction::executeButtonFunction(keyboardUnion buttonSequence) {
	uint8_t whichPosition = this->searchButtonSequenceInExecutableButtonsArray(
			buttonSequence);
	if (whichPosition == EXECUTALBE_BUTTONS_ALL_ARRAY_SIZE) {
		//pPrintf->feedPrintf("%s %c %x - there is no button in array.", "PASS TAG HERE"/*ptrRadioMenu->getCurrentNodeTag()*/, buttonSequence.array[0], buttonSequence.array[1]);
		this->noButtonInArrayMessage(buttonSequence);
		return false;
	}
	if (!this->ExecutableButtonsArray[whichPosition].functionPointer) {//== nullptr){
		pPrintf->feedPrintf(
				"%c %x - there is no function binded for this button.",
				buttonSequence.array[0], buttonSequence.array[1]);
		return false;
	}
	this->ExecutableButtonsArray[whichPosition].functionPointer();
	return true;
}

bool bindKeyboardToFunction::appendButtonArrayWithFunctionPointer(
		uint8_t buttonPlaceInArray, std::function<void()> newFunc) {
	if (buttonPlaceInArray >= EXECUTALBE_BUTTONS_ALL_ARRAY_SIZE) {
		pPrintf->feedPrintf(
				"%s You are trying to bind ExecutableButtonsArray[%d] but array size is ExecutableButtonsArray[%d]",
				"PASS TAG HERE", buttonPlaceInArray,
				EXECUTALBE_BUTTONS_ALL_ARRAY_SIZE);
		return false;
	}
	this->ExecutableButtonsArray[buttonPlaceInArray].functionPointer = newFunc;
	return true;

}

bool bindKeyboardToFunction::isButtonSequenceInExecutableButtonsArray(
		keyboardUnion buttonSequence) {
	if (this->searchButtonSequenceInExecutableButtonsArray(
			buttonSequence)==EXECUTALBE_BUTTONS_ALL_ARRAY_SIZE)
		return false;
	return true;
}

/*
 void keyboardToFunction::appendFunctionPointer(std::function<void()>* funcPtr, std::function<void()> newFunc){
 *funcPtr = newFunc;
 }*/

void bindKeyboardToFunction::noButtonInArrayMessage(keyboardUnion buttonSequence) {
	pPrintf->feedPrintf("%c %x - there is no button in array.",
			buttonSequence.array[0], buttonSequence.array[1]);
}

bool bindKeyboardToFunction::appendButtonArrayWithFunctionPointer(
		keyboardUnion buttonSequence, std::function<void()> newFunc) {
	uint8_t whichPosition = this->searchButtonSequenceInExecutableButtonsArray(
			buttonSequence);
	if (whichPosition == EXECUTALBE_BUTTONS_ALL_ARRAY_SIZE) {
		//pPrintf->feedPrintf("%s %c %x - there is no button in array.", "PASS TAG HERE"/*ptrRadioMenu->getCurrentNodeTag()*/, buttonSequence.array[0], buttonSequence.array[1]);
		this->noButtonInArrayMessage(buttonSequence);
		//assert(0);
		return false;
	}
	this->ExecutableButtonsArray[whichPosition].functionPointer = newFunc;
	return true;
}

/*
 *
 void keyboardToFunction::executeFunctionPointer(std::function<void()>* funcPtr){
 if (*funcPtr) {
 (*funcPtr)(); // Prawidłowe wywołanie std::function<void()>
 } else {
 pPrintf->feedPrintf("%s: Pointer to function is empty.", "TAG_NAME_HERE");
 }
 }
 */

bindKeyboardToFunction::~bindKeyboardToFunction() {
	// TODO Auto-generated destructor stub
	this->buildExecutableButtonsArrayEmpty();
}

