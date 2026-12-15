/*
 * menu_radioMenu_audio_sd.h
 *
 *  Created on: 15 lis 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_MENU_RADIOMENU_AUDIO_SD_H_
#define INC_SILELIS_CODE_MENU_RADIOMENU_AUDIO_SD_H_


void radioMenuAudioSd_Init(void *context);			//context: radioMenu* (z myList::bindCurrent / execCurrent*)
void radioMenuAudioSd_ReturnInit(void *context);
void radioMenuAudioSd_DestroyInit(void *context);
void radioMenuAudioSd_Led3Refresh(void *context);	//klawisz wirtualny LED3REFRESH_VIRTUAL_KEYBOARD - dioda statusu (led3) TEGO urządzenia; wiązana w ReturnInit


#endif /* INC_SILELIS_CODE_MENU_RADIOMENU_AUDIO_SD_H_ */
