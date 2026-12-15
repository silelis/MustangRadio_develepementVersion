/*
 * menu_radioMenu_audio_aux.h
 *
 *  Created on: 15 lis 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_MENU_RADIOMENU_AUDIO_AUX_H_
#define INC_SILELIS_CODE_MENU_RADIOMENU_AUDIO_AUX_H_


void radioMenuAudioAux_Init(void *context);			//context: radioMenu* (z myList::bindCurrent / execCurrent*)
void radioMenuAudioAux_ReturnInit(void *context);
void radioMenuAudioAux_DestroyInit(void *context);
void radioMenuAudioAux_Led3Refresh(void *context);	//klawisz wirtualny LED3REFRESH_VIRTUAL_KEYBOARD - dioda statusu (led3) TEGO urządzenia; wiązana w ReturnInit


#endif /* INC_SILELIS_CODE_MENU_RADIOMENU_AUDIO_AUX_H_ */
