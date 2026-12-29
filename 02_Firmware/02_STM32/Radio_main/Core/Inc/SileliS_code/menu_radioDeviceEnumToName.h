/*
 * menu_radioDeviceEnumToName.h
 *
 *  Created on: 22 gru 2026
 *      Author: dbank
 *
 * Urządzenie radia: enum (tożsamość - węzeł menu, led3, NVS) + nazwa (logi).
 * Opis i dokumentacja funkcji: menu_radioDeviceEnumToName.cpp; KONTEKST_MP3.md 9.0 pkt 1.
 */

#ifndef INC_SILELIS_CODE_MENU_RADIODEVICEENUMTONAME_H_
#define INC_SILELIS_CODE_MENU_RADIODEVICEENUMTONAME_H_

#include <SileliS_code/enums_structs/menu_radioDeviceEnumToName_enums_structs.h>
																		//typy klasy
#include <stdint.h>

//radioDeviceEnumToName - enum urządzeń, zakresy grup, funkcje sprawdzające (opis: .cpp)
//Enumy i struktury: menu_radioDeviceEnumToName_enums_structs.h - są częścią klasy.
class radioDeviceEnumToName : public radioDeviceEnumToNameTypes {
public:
	//przynależność do grupy (_FIRST <= device < _END); constexpr - także w static_assert (opis: .cpp)
	static constexpr bool isSetup(radioDevice_t device) {				//true - pozycja grupy SETUP
		return (device >= RADIO_DEVICE_SETUP_FIRST) && (device < RADIO_DEVICE_SETUP_END);
	}
	static constexpr bool isAudio(radioDevice_t device) {				//true - urządzenie grupy AUDIO (źródło dźwięku)
		return (device >= RADIO_DEVICE_AUDIO_FIRST) && (device < RADIO_DEVICE_AUDIO_END);
	}
	static constexpr bool isPeriphery(radioDevice_t device) {			//true - pozycja grupy PERIPHERY (korektor / peryferia)
		return (device >= RADIO_DEVICE_PERIPHERY_FIRST) && (device < RADIO_DEVICE_PERIPHERY_END);
	}
	static constexpr bool isMenuRoot(radioDevice_t device) {			//true - węzeł MainMenu (RADIO_DEVICE_MAIN_MENU_ROOT)
		return device == RADIO_DEVICE_MAIN_MENU_ROOT;
	}
	static constexpr bool isDevice(radioDevice_t device) {				//true - urządzenie którejkolwiek grupy lub MainMenu; false - NONE, *_END,
																		//spoza grup
		return isSetup(device) || isAudio(device) || isPeriphery(device) || isMenuRoot(device);
	}
	static constexpr const char* getGroupName(radioDevice_t device) {	//nazwa grupy do logów: "Audio" / "Periphery" / "Setup" / "MainMenu" / "?"
																		//(opis: .cpp)
		return isAudio(device) ? "Audio"
				: isPeriphery(device) ? "Periphery"
				: isSetup(device) ? "Setup"
				: isMenuRoot(device) ? "MainMenu"
				: "?";
	}

	static radioDeviceNameEnum_t getDeviceEnumAndName(radioDevice_t device);
																		//enum + nazwa (switch / case); NONE / *_END / spoza enuma - komunikat UART +
																		//assert(0) (opis: .cpp)

	explicit radioDeviceEnumToName() = delete;							//tylko składowe statyczne - obiektów się nie tworzy (błąd kompilacji);
																		//explicit - blokuje też radioDeviceEnumToName x{} (w C++17 klasa bez pól to
																		//agregat i {} omija konstruktor)
};

//kontrole przy kompilacji - za klasą (static_assert z funkcjami constexpr wewnątrz klasy = błąd "non-constant condition": klasa jeszcze niekompletna)
static_assert(radioDeviceEnumToName::RADIO_DEVICE_NONE == 0,
		"radioDevice_t: RADIO_DEVICE_NONE musi byc 0 (zero = brak / blad)");
static_assert(radioDeviceEnumToName::RADIO_DEVICE_MAIN_MENU_ROOT == UINT16_MAX,
		"radioDevice_t: RADIO_DEVICE_MAIN_MENU_ROOT musi byc UINT16_MAX (ostatnia wartosc)");
static_assert(radioDeviceEnumToName::RADIO_DEVICE_PERIPHERY_END < radioDeviceEnumToName::RADIO_DEVICE_MAIN_MENU_ROOT,
		"radioDevice_t: grupa dochodzi do RADIO_DEVICE_MAIN_MENU_ROOT");
static_assert(!radioDeviceEnumToName::isDevice(radioDeviceEnumToName::RADIO_DEVICE_NONE),
		"radioDevice_t: RADIO_DEVICE_NONE nie moze byc urzadzeniem");
static_assert(radioDeviceEnumToName::isMenuRoot(radioDeviceEnumToName::RADIO_DEVICE_MAIN_MENU_ROOT)
		&& !radioDeviceEnumToName::isSetup(radioDeviceEnumToName::RADIO_DEVICE_MAIN_MENU_ROOT)
		&& !radioDeviceEnumToName::isAudio(radioDeviceEnumToName::RADIO_DEVICE_MAIN_MENU_ROOT)
		&& !radioDeviceEnumToName::isPeriphery(radioDeviceEnumToName::RADIO_DEVICE_MAIN_MENU_ROOT),
		"radioDevice_t: RADIO_DEVICE_MAIN_MENU_ROOT nie moze nalezec do zadnej grupy");
static_assert(radioDeviceEnumToName::isDevice(radioDeviceEnumToName::RADIO_DEVICE_MAIN_MENU_ROOT),
		"radioDevice_t: isDevice() musi obejmowac RADIO_DEVICE_MAIN_MENU_ROOT");

#endif /* INC_SILELIS_CODE_MENU_RADIODEVICEENUMTONAME_H_ */
