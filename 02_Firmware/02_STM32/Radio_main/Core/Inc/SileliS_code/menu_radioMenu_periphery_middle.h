/*
 * menu_radioMenu_periphery_middle.h
 *
 *  Created on: 15 lis 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_MENU_RADIOMENU_PERIPHERY_MIDDLE_H_
#define INC_SILELIS_CODE_MENU_RADIOMENU_PERIPHERY_MIDDLE_H_


void radioMenuPeripheryMiddle_Init(void *context);			//context: radioMenu* (z myList::bindCurrent / execCurrent*)
void radioMenuPeripheryMiddle_DestroyInit(void *context);
void radioMenuPeripheryMiddle_Led3Refresh(void *context);	//klawisz wirtualny LED3REFRESH_VIRTUAL_KEYBOARD - dioda statusu (led3) TEGO urządzenia; wiązana w ReturnInit
void radioMenuPeripheryMiddle_ReturnInit(void *context);	//klawisze, stepper, LED - z Init oraz po restarcie ESP32 (łącze UP); z menu do peryferium się nie "wraca" (wyjście zawsze DestroyInit)


#endif /* INC_SILELIS_CODE_MENU_RADIOMENU_PERIPHERY_MIDDLE_H_ */
