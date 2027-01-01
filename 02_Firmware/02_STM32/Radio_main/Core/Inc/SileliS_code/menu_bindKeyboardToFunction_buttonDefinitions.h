#ifndef INC_SILELIS_CODE_MENU_BINDKEYBOARDTOFUNCTION_BUTTONDEFINITIONS_H_
#define INC_SILELIS_CODE_MENU_BINDKEYBOARDTOFUNCTION_BUTTONDEFINITIONS_H_

/*---------------------------------------------------------------
 * Tablica bindKeyboardToFunction::ExecutableButtonsArray[]:
 *  - pozycje [0 .. EXECUTALBE_BUTTONS_ARRAY_SIZE-1] - klawisze FIZYCZNE
 *    (z klawiatury ESP32), w tym [0..6] klawisze głównego menu
 *    (bindowane raz w konstruktorze radioMenu, nie czyszczone);
 *  - pozycje [EXECUTALBE_BUTTONS_ARRAY_SIZE .. EXECUTALBE_BUTTONS_ALL_ARRAY_SIZE-1]
 *    - klawisze WIRTUALNE (kod HMI_INPUT_VIRTUAL 'N', wkładane do kolejki
 *    menu przez sam STM32, nie z klawiatury) - lista na końcu pliku.
 *  Zasady bindowania klawiszy wirtualnych:
 *  - klawisz całego menu (np. ESP32_LINK_RESTORED_VIRTUAL_KEYBOARD) - raz, w konstruktorze
 *    radioMenu, jak klawisze głównego menu; pozycja wypełniana raz
 *    (buildExecutableButtonsArrayEmpty, blok radioMenuButtonsAssignedInMainMenu);
 *  - klawisz konkretnego urządzenia - w ReturnInit tego urządzenia, razem
 *    z jego klawiszami fizycznymi.
 *  Klawisze urządzeń ([7..25]) odpina buildExecutableButtonsArrayEmpty()
 *  przy każdej zmianie urządzenia (radioMenu: następne audio / peryferium,
 *  wyjście z peryferiów - timeout, długie EQ, VOL; wybór audio po numerze).
 *  Nowy klawisz wirtualny: #define na końcu pliku + pozycja w
 *  buildExecutableButtonsArrayEmpty() + zwiększenie
 *  EXECUTALBE_BUTTONS_VIRTUAL_KEYBOARD_ARRAY_SIZE.
 *---------------------------------------------------------------*/
#define EXECUTALBE_BUTTONS_ARRAY_SIZE 					26		//klawisze FIZYCZNE (z klawiatury ESP32)
#define EXECUTALBE_BUTTONS_VIRTUAL_KEYBOARD_ARRAY_SIZE	3		//klawisze WIRTUALNE (kod HMI_INPUT_VIRTUAL 'N') - lista na końcu pliku
#define EXECUTALBE_BUTTONS_ALL_ARRAY_SIZE				(EXECUTALBE_BUTTONS_ARRAY_SIZE + EXECUTALBE_BUTTONS_VIRTUAL_KEYBOARD_ARRAY_SIZE)
																//rozmiar tablicy ExecutableButtonsArray i wartość "nie znaleziono" w
																//searchButtonSequenceInExecutableButtonsArray()

#define POWER_ON_OFF_SHORT_PRESS					{'b', 0x7e}
//#define POWER_ON_OFF_LONG_PRESS						{'B', 0xfe}
#define POWER_ON_OFF_LONG_RELEASED					{HMI_INPUT_BUTTON, KBRD_VALUE_POWER_LONG}
#define VOL_INCREMENT								{'v', 0x04}
#define VOL_DECREMENT								{'v', 0xfc}

#define EQUALIZER_SHORT_PRESS						{'b', 0x3f}
//#define EQUALIZER_LONG_PRESS						{'B', 0xbf}
#define EQUALIZER_LONG_RELEASED						{'b', 0xbf}	//aka. RETURN_FROM_EQUALIZER
#define EQUALIZER_INCREMENT							{'e', 0x04}
#define EQUALIZER_DECREMENT							{'e', 0xfc}
#define RETURN_FROM_EQUALIZER_MENU					EQUALIZER_LONG_RELEASED

#define BUT1_SHORT_PRESS							{'b', 0x7d}
#define BUT1_LONG_PRESS								{'B', 0xfd}
#define BUT1_LONG_RELEASED							{'b', 0xfd}

#define BUT2_SHORT_PRESS							{'b', 0x7b}
#define BUT2_LONG_PRESS								{'B', 0xfb}
#define BUT2_LONG_RELEASED							{'b', 0xfb}

#define BUT3_SHORT_PRESS							{'b', 0x77}
#define BUT3_LONG_PRESS								{'B', 0xf7}
#define BUT3_LONG_RELEASED							{'b', 0xf7}

#define BUT4_SHORT_PRESS							{'b', 0x6f}
#define BUT4_LONG_PRESS								{'B', 0xef}
#define BUT4_LONG_RELEASED							{'b', 0xef}

#define BUT5_SHORT_PRESS							{'b', 0x5f}
#define BUT5_LONG_PRESS								{'B', 0xdf}
#define BUT5_LONG_RELEASED							{'b', 0xdf}

//#define BUT1_BUT3_SHORT_PRESS						{'b', 0b01110101}
//#define BUT1_BUT3_LONG_PRESS						{'B', 0xf5}
#define BUT1_BUT3_LONG_RELEASED						{'b', 0xf5}	//aka. TUNE_LEFT_TIP_BOARDER
#define TUNE_LEFT_TIP_BOARDER						BUT1_BUT3_LONG_RELEASED

//#define BUT3_BUT5_SHORT_PRESS						{'b', 0b01010111}
//#define BUT3_BUT5_LONG_PRESS						{'B', 0xd7}
#define BUT3_BUT5_LONG_RELEASED						{'b', 0xd7}	//aka. TUNE_RIGHT_TIP_BOARDER
#define TUNE_RIGHT_TIP_BOARDER						BUT3_BUT5_LONG_RELEASED

//#define BUT2_BUT3_BUT4_EQUALIZER_SHORT_PRESS			{'b', 0b0010 0011}
//#define BUT2_BUT3_BUT4_EQUALIZER_LONG_PRESS			{'B', 0xa3}
#define BUT2_BUT3_BUT4_EQUALIZER_LONG_RELEASED		{HMI_INPUT_BUTTON, KBRD_VALUE_RESET_TO_DEFAULT}	//aka. RESET_TO_DEFAULT
#define RESET_TO_DEFAULT							BUT2_BUT3_BUT4_EQUALIZER_LONG_RELEASED

//KLAWISZE WIRTUALNE (HMI_INPUT_VIRTUAL 'N' - "null keyboard"; nie z klawiatury ESP32, wkładane do kolejki menu przez STM32)
//ESP32_LINK_RESTORED_VIRTUAL_KEYBOARD - łącze z ESP32 przeszło w UP (start, restart ESP32 lub STM32, powrót po utracie łącza): parser
//(esp32Link::handleSyncAck) wkłada go do kolejki menu, task menu woła radioMenu::menuFunction_esp32LinkRestored()
//-> ReturnInit bieżącego urządzenia (odtworzenie diod, silnika, klawiszy w ESP32). Bindowany raz w konstruktorze radioMenu.
#define ESP32_LINK_RESTORED_VIRTUAL_KEYBOARD		{HMI_INPUT_VIRTUAL, 0x01}
//ESP32_LINK_LOST_POWER_OFF_VIRTUAL_KEYBOARD - łącze z ESP32 DOWN nieprzerwanie I2C_LINK_DOWN_TO_POWER_OFF_MS (S4c, tylko Release):
//task i2cLink (esp32Link::checkDownTooLong) wkłada go do kolejki menu, task menu woła
//radioMenu::menuFunction_esp32LinkLostPowerOff() -> radioPowerOff(). Bindowany raz w konstruktorze radioMenu.
#define ESP32_LINK_LOST_POWER_OFF_VIRTUAL_KEYBOARD	{HMI_INPUT_VIRTUAL, 0x02}
//LED3REFRESH_VIRTUAL_KEYBOARD - zmienił się stan, od którego zależy dioda statusu (led3, errorLed) bieżącego źródła
//(BT: połączenie z telefonem; później SD/USB: nośnik, FM/AM/DAB: antena): wykrywający zmianę woła
//parserFunction::led3RefreshToRadioMenu(), task menu woła funkcję led3 BIEŻĄCEGO urządzenia. Klawisz URZĄDZENIA:
//każde urządzenie audio i peryferium wiąże własną funkcję led3 w swoim ReturnInit; odpina go
//buildExecutableButtonsArrayEmpty() przy zmianie urządzenia.
#define LED3REFRESH_VIRTUAL_KEYBOARD				{HMI_INPUT_VIRTUAL, 0x03}

#endif /* INC_SILELIS_CODE_MENU_BINDKEYBOARDTOFUNCTION_BUTTONDEFINITIONS_H_ */
