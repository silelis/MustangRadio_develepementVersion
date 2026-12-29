/*
 * menu_radioDeviceEnumToName_enums_structs.h
 *
 *  Created on: Dec 29, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_MENU_RADIODEVICEENUMTONAME_ENUMS_STRUCTS_H_
#define INC_SILELIS_CODE_MENU_RADIODEVICEENUMTONAME_ENUMS_STRUCTS_H_

#include <stdint.h>

//Enumy i struktury klasy radioDeviceEnumToName - osobno, żeby deklaracja klasy była krótka. radioDeviceEnumToName po nich dziedziczy,
//więc są jej częścią. Same definicje typów: nie zajmują pamięci, nie tworzyć obiektu tej klasy.
class radioDeviceEnumToNameTypes {
public:
	//grupy: SETUP 1-999, AUDIO od 1000, PERIPHERY od 2000; nowe urządzenie dopisywać NA KOŃCU grupy (przed _END) - wartości zapisywane w NVS;
	//MAIN_MENU_ROOT = UINT16_MAX - pojedyncza wartość poza grupami, ZAWSZE ostatnia w enumie
	enum radioDevice_t : uint16_t {
		RADIO_DEVICE_NONE = 0,								//brak urządzenia / wartość nieprawidłowa (np. pusty NVS)

		//--- SETUP 1-999: menu konfiguracji (tylko przy pustym NVS) ---
		RADIO_DEVICE_SETUP_FIRST = 1,
		RADIO_SETUP_USER_REGION = RADIO_DEVICE_SETUP_FIRST,	//pierwsze uruchomienia radio (lub po resecie ustawień) ustawienie regionu odbioru
		RADIO_SETUP_TIP_CAL_LEFT,							//pierwsze uruchomienia radio (lub po resecie ustawień) kalibracja softwareowa wskazówki -
															//lewo
		RADIO_SETUP_TIP_CAL_RIGHT,							//pierwsze uruchomienia radio (lub po resecie ustawień) kalibracja softwareowa wskazówki -
															//prawo
		RADIO_SETUP_BACKLIGHT,								//pierwsze uruchomienia radio (lub po resecie ustawień) ustawienie podświetlenia
		RADIO_DEVICE_SETUP_END,								//pierwsza wolna wartość grupy

		//--- AUDIO 1000-1999 ---
		RADIO_DEVICE_AUDIO_FIRST = 1000,
		RADIO_DEVICE_FM = RADIO_DEVICE_AUDIO_FIRST,
		RADIO_DEVICE_DAB_PLUS,
		RADIO_DEVICE_AM,
		RADIO_DEVICE_BLUETOOTH,
		RADIO_DEVICE_USB,
		RADIO_DEVICE_SD,
		RADIO_DEVICE_AUX,
		RADIO_DEVICE_AUDIO_END,								//pierwsza wolna wartość grupy

		//--- PERIPHERY 2000-2999 ---
		RADIO_DEVICE_PERIPHERY_FIRST = 2000,
		RADIO_DEVICE_ANTENA = RADIO_DEVICE_PERIPHERY_FIRST,
		RADIO_DEVICE_TREBLE,
		RADIO_DEVICE_MIDDLE,
		RADIO_DEVICE_BASS,
		RADIO_DEVICE_SUBWOOFER,
		RADIO_DEVICE_LH_BOOST,
		RADIO_DEVICE_LEFT_RIGHT,
		RADIO_DEVICE_FRONT_REAR,
		RADIO_DEVICE_BACKLIGHT,								//celowo także w SETUP (RADIO_SETUP_BACKLIGHT) - inne miejsce obsługi (menu peryferiów vs
															//konfiguracja), docelowo te same Init / ReturnInit / DestroyInit
		RADIO_DEVICE_TIP_CAL_LEFT,							//celowo także w SETUP (RADIO_SETUP_TIP_CAL_LEFT) - inne miejsce obsługi (menu peryferiów
															//vs konfiguracja), docelowo te same Init / ReturnInit / DestroyInit
		RADIO_DEVICE_TIP_CAL_RIGHT,							//celowo także w SETUP (RADIO_SETUP_TIP_CAL_RIGHT) - jak wyżej
		RADIO_DEVICE_PERIPHERY_END,							//pierwsza wolna wartość grupy

		//--- korzeń menu: jedna wartość, nie grupa, nie lista przewijana; MUSI być ostatnia (kolejna wartość > UINT16_MAX = błąd kompilacji) ---
		RADIO_DEVICE_MAIN_MENU_ROOT = UINT16_MAX,			//węzeł MainMenu (klawisze główne: power, VOL, EQU) - lista radioMainMenu
	};

	//kontrola zakresów - błąd kompilacji, gdy grupa wyjdzie poza swój tysiąc
	static_assert(RADIO_DEVICE_SETUP_END <= RADIO_DEVICE_AUDIO_FIRST, "radioDevice_t: grupa SETUP poza zakresem 1-999");
	static_assert(RADIO_DEVICE_AUDIO_END <= RADIO_DEVICE_PERIPHERY_FIRST, "radioDevice_t: grupa AUDIO poza zakresem 1000-1999");
	static_assert(RADIO_DEVICE_PERIPHERY_END <= 3000, "radioDevice_t: grupa PERIPHERY poza zakresem 2000-2999");

	struct radioDeviceNameEnum_t {							//urządzenie: enum + nazwa (8 B - przekazywać przez wartość)
		radioDevice_t enumVal;								//enum urządzenia - tożsamość (porównania, NVS, wybór urządzenia)
		const char *pName;									//nazwa urządzenia - tylko logi; stały tekst we flash, nigdy nullptr
	};
};

#endif /* INC_SILELIS_CODE_MENU_RADIODEVICEENUMTONAME_ENUMS_STRUCTS_H_ */
