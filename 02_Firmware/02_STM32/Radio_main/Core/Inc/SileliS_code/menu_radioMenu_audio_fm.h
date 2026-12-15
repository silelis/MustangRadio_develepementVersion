/*
 * menu_radioMenu_audio_fm.h
 *
 *  Created on: 15 lis 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_MENU_RADIOMENU_AUDIO_FM_H_
#define INC_SILELIS_CODE_MENU_RADIOMENU_AUDIO_FM_H_


void radioMenuAudioFm_Init(void *context);			//context: radioMenu* (z myList::bindCurrent / execCurrent*)
void radioMenuAudioFm_ReturnInit(void *context);
void radioMenuAudioFm_DestroyInit(void *context);
void radioMenuAudioFm_Led3Refresh(void *context);	//klawisz wirtualny LED3REFRESH_VIRTUAL_KEYBOARD - dioda statusu (led3) TEGO urządzenia; wiązana w ReturnInit


#endif /* INC_SILELIS_CODE_MENU_RADIOMENU_AUDIO_FM_H_ */
