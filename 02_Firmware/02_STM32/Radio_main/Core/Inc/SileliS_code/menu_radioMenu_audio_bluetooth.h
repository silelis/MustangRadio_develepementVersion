/*
 * menu_radioMenu_audio_bluetooth.h
 *
 *  Created on: 15 lis 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_MENU_RADIOMENU_AUDIO_BLUETOOTH_H_
#define INC_SILELIS_CODE_MENU_RADIOMENU_AUDIO_BLUETOOTH_H_

#include "comunicationProtocol.h"							//bt_AudioCommand

void radioMenuAudioBluetooth_Init(void *context);			//context: radioMenu* (z myList::bindCurrent / execCurrent*)
void radioMenuAudioBluetooth_ReturnInit(void *context);
void radioMenuAudioBluetooth_DestroyInit(void *context);
//LED3 - KOLOR USTAWIA TYLKO xxx_Led3Refresh() URZĄDZENIA AKTYWNEGO W MENU!
//task / parser: zapis stanu -> led3RefreshToRadioMenu(swój enum) -> klawisz wirtualny -> ta funkcja (task menu): stan -> kolor -> wysłanie diod
//NIE wołać wprost z innego tasku; pełny opis: .cpp
void radioMenuAudioBluetooth_Led3Refresh(void *context);	//klawisz wirtualny LED3REFRESH_VIRTUAL_KEYBOARD - dioda statusu (led3) TEGO urządzenia;
															//wiązana w ReturnInit
void radioMenuAudioBluetooth_AudioCommand(void *context, bt_AudioCommand audioCommand);
															//klawisze BT (BUT2, BUT3, BUT4) - komenda audio do telefonu; wiązana w ReturnInit


#endif /* INC_SILELIS_CODE_MENU_RADIOMENU_AUDIO_BLUETOOTH_H_ */
