/*
 * menu_menuPrototype_enums_structs.h
 *
 *  Created on: Dec 29, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_MENU_MENUPROTOTYPE_ENUMS_STRUCTS_H_
#define INC_SILELIS_CODE_MENU_MENUPROTOTYPE_ENUMS_STRUCTS_H_

#include "comunicationStructures.h"	//hmiLeds, stepperMotorStruct

//Enumy i struktury klasy menuPrototype - osobno, żeby deklaracja klasy była krótka. menuPrototype po nich dziedziczy,
//więc są jej częścią. Same definicje typów: nie zajmują pamięci, nie tworzyć obiektu tej klasy.
class menuPrototypeTypes {
protected:							//tylko dla menuPrototype
    struct HumanMachineInterfaceStruct {
        hmiLeds leds;
        static bool backlight;
        stepperMotorStruct stepperMotorData;
    };
};

#endif /* INC_SILELIS_CODE_MENU_MENUPROTOTYPE_ENUMS_STRUCTS_H_ */
