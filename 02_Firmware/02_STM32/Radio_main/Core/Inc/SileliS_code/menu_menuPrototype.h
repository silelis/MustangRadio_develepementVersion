/*
 * menu_menuPrototype.h
 *
 *  Created on: Nov 29, 2025
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_MENU_MENUPROTOTYPE_H_
#define INC_SILELIS_CODE_MENU_MENUPROTOTYPE_H_

#include <SileliS_code/enums_structs/menu_menuPrototype_enums_structs.h>
										//typy klasy
#include <SileliS_code/menu_bindKeyboardToFunction.h>
#include "myPrintfTask/myPrintfTask.h"
#include "comunicationStructures.h"

//Enumy i struktury: menu_menuPrototype_enums_structs.h - są częścią klasy.
class menuPrototype : protected bindKeyboardToFunction, public menuPrototypeTypes {
public:
	menuPrototype();
	~menuPrototype();
	virtual void deviceInit();
	virtual void deviceDestroyInit();
	virtual void deviceReturnInit();

protected:
	virtual void deviceOn(void);
	virtual void deviceOff(void);

private:
    HumanMachineInterfaceStruct humanMachineInterface;
};

#endif /* INC_SILELIS_CODE_MENU_MENUPROTOTYPE_H_ */
