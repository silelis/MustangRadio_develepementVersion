/*
 * menu_radioMenu_audio_usb.h
 *
 *  Created on: 15 lis 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_MENU_RADIOMENU_AUDIO_USB_H_
#define INC_SILELIS_CODE_MENU_RADIOMENU_AUDIO_USB_H_


void radioMenuAudioUsb_Init(void *context);			//context: radioMenu* (z myList::bindCurrent / execCurrent*)
void radioMenuAudioUsb_ReturnInit(void *context);
void radioMenuAudioUsb_DestroyInit(void *context);
//LED3 - KOLOR USTAWIA TYLKO xxx_Led3Refresh() URZĄDZENIA AKTYWNEGO W MENU!
//task / parser: zapis stanu -> led3RefreshToRadioMenu(swój enum) -> klawisz wirtualny -> ta funkcja (task menu): stan -> kolor -> wysłanie diod
//NIE wołać wprost z innego tasku; pełny opis: .cpp
void radioMenuAudioUsb_Led3Refresh(void *context);	//klawisz wirtualny LED3REFRESH_VIRTUAL_KEYBOARD - dioda statusu (led3) TEGO urządzenia; wiązana w
													//ReturnInit


#endif /* INC_SILELIS_CODE_MENU_RADIOMENU_AUDIO_USB_H_ */
