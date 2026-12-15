/*
 * menu_radioMenu_audio_dab.h
 *
 *  Created on: 15 lis 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_MENU_RADIOMENU_AUDIO_DAB_H_
#define INC_SILELIS_CODE_MENU_RADIOMENU_AUDIO_DAB_H_


void radioMenuAudioDab_Init(void *context);			//context: radioMenu* (z myList::bindCurrent / execCurrent*)
void radioMenuAudioDab_ReturnInit(void *context);
void radioMenuAudioDab_DestroyInit(void *context);
void radioMenuAudioDab_Led3Refresh(void *context);	//klawisz wirtualny LED3REFRESH_VIRTUAL_KEYBOARD - dioda statusu (led3) TEGO urządzenia; wiązana w ReturnInit


#endif /* INC_SILELIS_CODE_MENU_RADIOMENU_AUDIO_DAB_H_ */
