/*
 * menu_radioMenu_periphery_subwoofer.h
 *
 *  Created on: 15 lis 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_MENU_RADIOMENU_PERIPHERY_SUBWOOFER_H_
#define INC_SILELIS_CODE_MENU_RADIOMENU_PERIPHERY_SUBWOOFER_H_


void radioMenuPeripherySubwoofer_Init(void *context);			//context: radioMenu* (z myList::bindCurrent / execCurrent*)
void radioMenuPeripherySubwoofer_DestroyInit(void *context);
//LED3 - KOLOR USTAWIA TYLKO xxx_Led3Refresh() URZĄDZENIA AKTYWNEGO W MENU!
//task / parser: zapis stanu -> led3RefreshToRadioMenu(swój enum) -> klawisz wirtualny -> ta funkcja (task menu): stan -> kolor -> wysłanie diod
//NIE wołać wprost z innego tasku; pełny opis: .cpp
void radioMenuPeripherySubwoofer_Led3Refresh(void *context);	//klawisz wirtualny LED3REFRESH_VIRTUAL_KEYBOARD - dioda statusu (led3) TEGO
																//urządzenia; wiązana w ReturnInit
void radioMenuPeripherySubwoofer_ReturnInit(void *context);		//klawisze, stepper, LED - z Init oraz po restarcie ESP32 (łącze UP); z menu do
																//peryferium się nie "wraca" (wyjście zawsze DestroyInit)


#endif /* INC_SILELIS_CODE_MENU_RADIOMENU_PERIPHERY_SUBWOOFER_H_ */
