/*
 * menu_radioMenu_periphery_lhBoost.h
 *
 *  Created on: 15 lis 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_MENU_RADIOMENU_PERIPHERY_LHBOOST_H_
#define INC_SILELIS_CODE_MENU_RADIOMENU_PERIPHERY_LHBOOST_H_


void radioMenuPeripheryLhBoost_Init(void *context);			//context: radioMenu* (z myList::bindCurrent / execCurrent*)
void radioMenuPeripheryLhBoost_DestroyInit(void *context);
void radioMenuPeripheryLhBoost_Led3Refresh(void *context);	//klawisz wirtualny LED3REFRESH_VIRTUAL_KEYBOARD - dioda statusu (led3) TEGO urządzenia; wiązana w ReturnInit
void radioMenuPeripheryLhBoost_ReturnInit(void *context);	//klawisze, stepper, LED - z Init oraz po restarcie ESP32 (łącze UP); z menu do peryferium się nie "wraca" (wyjście zawsze DestroyInit)


#endif /* INC_SILELIS_CODE_MENU_RADIOMENU_PERIPHERY_LHBOOST_H_ */
