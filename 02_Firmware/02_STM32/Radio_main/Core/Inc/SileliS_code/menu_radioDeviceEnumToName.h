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

#include <stdint.h>

//radioDeviceEnumToName - enum urządzeń, zakresy grup, funkcje sprawdzające (opis: .cpp)
class radioDeviceEnumToName {
public:
	//grupy: SETUP 1-999, AUDIO od 1000, PERIPHERY od 2000; nowe urządzenie dopisywać NA KOŃCU grupy (przed _END) - wartości zapisywane w NVS;
	//MAIN_MENU_ROOT = UINT16_MAX - pojedyncza wartość poza grupami, ZAWSZE ostatnia w enumie
	enum radioDevice_t : uint16_t {
		RADIO_DEVICE_NONE = 0,				//brak urządzenia / wartość nieprawidłowa (np. pusty NVS)

		//--- SETUP 1-999: menu konfiguracji (tylko przy pustym NVS) ---
		RADIO_DEVICE_SETUP_FIRST = 1,
		RADIO_SETUP_USER_REGION = RADIO_DEVICE_SETUP_FIRST,	//pierwsze uruchomienia radio (lub po resecie ustawień) ustawienie regionu odbioru
		RADIO_SETUP_TIP_CAL_LEFT,			//pierwsze uruchomienia radio (lub po resecie ustawień) kalibracja softwareowa wskazówki - lewo
		RADIO_SETUP_TIP_CAL_RIGHT,			//pierwsze uruchomienia radio (lub po resecie ustawień) kalibracja softwareowa wskazówki - prawo
		RADIO_SETUP_BACKLIGHT,				//pierwsze uruchomienia radio (lub po resecie ustawień) ustawienie podświetlenia
		RADIO_DEVICE_SETUP_END,				//pierwsza wolna wartość grupy

		//--- AUDIO 1000-1999 ---
		RADIO_DEVICE_AUDIO_FIRST = 1000,
		RADIO_DEVICE_FM = RADIO_DEVICE_AUDIO_FIRST,
		RADIO_DEVICE_DAB_PLUS,
		RADIO_DEVICE_AM,
		RADIO_DEVICE_BLUETOOTH,
		RADIO_DEVICE_USB,
		RADIO_DEVICE_SD,
		RADIO_DEVICE_AUX,
		RADIO_DEVICE_AUDIO_END,				//pierwsza wolna wartość grupy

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
		RADIO_DEVICE_BACKLIGHT,				//celowo także w SETUP (RADIO_SETUP_BACKLIGHT) - inne miejsce obsługi (menu peryferiów vs konfiguracja), docelowo te same Init / ReturnInit / DestroyInit
		RADIO_DEVICE_TIP_CAL_LEFT,			//celowo także w SETUP (RADIO_SETUP_TIP_CAL_LEFT) - inne miejsce obsługi (menu peryferiów vs konfiguracja), docelowo te same Init / ReturnInit / DestroyInit
		RADIO_DEVICE_TIP_CAL_RIGHT,			//celowo także w SETUP (RADIO_SETUP_TIP_CAL_RIGHT) - jak wyżej
		RADIO_DEVICE_PERIPHERY_END,			//pierwsza wolna wartość grupy

		//--- korzeń menu: jedna wartość, nie grupa, nie lista przewijana; MUSI być ostatnia (kolejna wartość > UINT16_MAX = błąd kompilacji) ---
		RADIO_DEVICE_MAIN_MENU_ROOT = UINT16_MAX,	//węzeł MainMenu (klawisze główne: power, VOL, EQU) - lista radioMainMenu
	};

	//kontrola zakresów - błąd kompilacji, gdy grupa wyjdzie poza swój tysiąc
	static_assert(RADIO_DEVICE_SETUP_END <= RADIO_DEVICE_AUDIO_FIRST, "radioDevice_t: grupa SETUP poza zakresem 1-999");
	static_assert(RADIO_DEVICE_AUDIO_END <= RADIO_DEVICE_PERIPHERY_FIRST, "radioDevice_t: grupa AUDIO poza zakresem 1000-1999");
	static_assert(RADIO_DEVICE_PERIPHERY_END <= 3000, "radioDevice_t: grupa PERIPHERY poza zakresem 2000-2999");

	//przynależność do grupy (_FIRST <= device < _END); constexpr - także w static_assert (opis: .cpp)
	static constexpr bool isSetup(radioDevice_t device) {			//true - pozycja grupy SETUP
		return (device >= RADIO_DEVICE_SETUP_FIRST) && (device < RADIO_DEVICE_SETUP_END);
	}
	static constexpr bool isAudio(radioDevice_t device) {			//true - urządzenie grupy AUDIO (źródło dźwięku)
		return (device >= RADIO_DEVICE_AUDIO_FIRST) && (device < RADIO_DEVICE_AUDIO_END);
	}
	static constexpr bool isPeriphery(radioDevice_t device) {		//true - pozycja grupy PERIPHERY (korektor / peryferia)
		return (device >= RADIO_DEVICE_PERIPHERY_FIRST) && (device < RADIO_DEVICE_PERIPHERY_END);
	}
	static constexpr bool isMenuRoot(radioDevice_t device) {		//true - węzeł MainMenu (RADIO_DEVICE_MAIN_MENU_ROOT)
		return device == RADIO_DEVICE_MAIN_MENU_ROOT;
	}
	static constexpr bool isDevice(radioDevice_t device) {			//true - urządzenie którejkolwiek grupy lub MainMenu; false - NONE, *_END, spoza grup
		return isSetup(device) || isAudio(device) || isPeriphery(device) || isMenuRoot(device);
	}
	static constexpr const char* getGroupName(radioDevice_t device) {	//nazwa grupy do logów: "Audio" / "Periphery" / "Setup" / "MainMenu" / "?" (opis: .cpp)
		return isAudio(device) ? "Audio"
				: isPeriphery(device) ? "Periphery"
				: isSetup(device) ? "Setup"
				: isMenuRoot(device) ? "MainMenu"
				: "?";
	}

	struct radioDeviceNameEnum_t {			//urządzenie: enum + nazwa (8 B - przekazywać przez wartość)
		radioDevice_t enumVal;				//enum urządzenia - tożsamość (porównania, NVS, wybór urządzenia)
		const char *pName;					//nazwa urządzenia - tylko logi; stały tekst we flash, nigdy nullptr
	};
	static radioDeviceNameEnum_t getDeviceEnumAndName(radioDevice_t device);	//enum + nazwa (switch / case); NONE / *_END / spoza enuma - komunikat UART + assert(0) (opis: .cpp)

	explicit radioDeviceEnumToName() = delete;	//tylko składowe statyczne - obiektów się nie tworzy (błąd kompilacji); explicit - blokuje też radioDeviceEnumToName x{} (w C++17 klasa bez pól to agregat i {} omija konstruktor)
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
