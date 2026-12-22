/*
 * menu_radioDeviceEnumToName.cpp
 *
 *  Created on: 22 gru 2026
 *      Author: dbank
 *
 * Urządzenie radia: enum (tożsamość) + nazwa - opis klasy i dokumentacja
 * funkcji (deklaracje: menu_radioDeviceEnumToName.h).
 * Funkcje constexpr i szablony MUSZĄ mieć ciało w .h (kompilator liczy je
 * w miejscu użycia) - ich dokumentacja jest tutaj, w sekcji
 * "FUNKCJE ZDEFINIOWANE W .h".
 */
#include <SileliS_code/menu_radioDeviceEnumToName.h>
#include "myPrintfTask/myPrintfTask.h"	//feedPrintf - komunikat o nieprawidłowym urządzeniu
#include <assert.h>

extern myPrintfTask *pPrintf;

/********************************************************************
 * radioDeviceEnumToName - tożsamość urządzenia / pozycji menu radia
 * (audio, peryferia, konfiguracja) jako jedna liczba + nazwa.
 *
 * PO CO: dziś urządzenie rozpoznawane jest po napisie węzła menu
 * ("FM", "USB"…) albo po pozycji węzła w menu (switchToAudioDevice)
 * - nazwy są powielone w kilku plikach, a numer węzła zależy od
 * kolejności na liście (rozjazd: start na indeksie 4 = Bluetooth,
 * komentarz mówi FM). Enum jest JEDYNYM źródłem tożsamości:
 * - węzeł menu przechowuje enum + nazwę (logi),
 * - przełączanie urządzenia po POZYCJI w menu (switchToAudioDevice),
 *   enum tylko do tożsamości,
 * - led3: nadawca zgłasza swój enum, klawisz LED3REFRESH tylko gdy
 *   nadawca jest bieżącym urządzeniem (wariant E1 - zgłoszenia od
 *   nieużywanego urządzenia są pomijane; porównanie liczb, nie napisów),
 * - NVS: zapis ostatnio używanego urządzenia audio (start radia).
 *
 * GRUPY (każda ma swój tysiąc wartości - grupa rozpoznawalna po
 * wartości, dopisanie urządzenia w jednej grupie nie przesuwa
 * wartości innych grup, więc zapis w NVS pozostaje ważny):
 * - SETUP 1-999         - menu konfiguracji przy pierwszym uruchomieniu
 *                         (pusty NVS / po resecie ustawień),
 * - AUDIO 1000-1999     - źródła dźwięku (przełączane klawiszem VOL),
 * - PERIPHERY 2000-2999 - peryferia / korektor (klawisz EQU).
 * _FIRST = pierwsza wartość grupy (= pierwsze urządzenie), _END =
 * pierwsza WOLNA wartość (liczba elementów = _END - _FIRST, pusta
 * grupa = 0). Listy menu budowane jawnie, linia na urządzenie.
 * TIP_CAL_LEFT / TIP_CAL_RIGHT / BACKLIGHT celowo w SETUP i PERIPHERY
 * (inne miejsce obsługi, docelowo wspólne Init / ReturnInit / DestroyInit).
 * Węzeł MainMenu = RADIO_DEVICE_MAIN_MENU_ROOT = UINT16_MAX: pojedyncza
 * wartość poza grupami (nie lista przewijana), ostatnia w enumie.
 * Wyczyszczona pamięć (0xFFFF) czyta się jako MAIN_MENU_ROOT, nie NONE -
 * odczyt urządzenia z NVS zawsze walidować isAudio().
 *
 * @warning Nowe urządzenie dopisywać NA KOŃCU grupy (przed _END) -
 * 			wstawienie w środek zmienia wartości zapisane w NVS.
 * @warning Typ uint16_t - nigdy nie przekazywać urządzenia jako uint8_t
 * 			(obcięcie: RADIO_DEVICE_SD 1005 -> 237; uint8_t w myList to
 * 			POZYCJA węzła, nie urządzenie). Nie mieści się w 2. bajcie
 * 			klawisza wirtualnego (filtr led3 tylko wariant E1, u nadawcy).
 * @note   Opis: KONTEKST_MP3.md 9.0 pkt 1; start na ostatnim
 * 			urządzeniu: KONTEKST_NVS_ZAPISYWANIE_USTAWIEN.md 2.6.
 *******************************************************************/


/*===================================================================
 * FUNKCJE ZDEFINIOWANE W .h (constexpr) - dokumentacja
 *===================================================================*/

/********************************************************************
 * @brief  radioDeviceEnumToName::isSetup() - czy wartość jest pozycją
 * 			grupy SETUP (menu konfiguracji przy pierwszym uruchomieniu /
 * 			po resecie ustawień).
 *
 * PO CO: rozpoznanie grupy po samej wartości enuma (każda grupa ma
 * swój tysiąc) - np. budowanie listy konfiguracji tylko z pozycji
 * SETUP, rozróżnienie w logach / led3, skąd wywołano wspólne funkcje
 * Init (RADIO_SETUP_TIP_CAL_LEFT vs RADIO_DEVICE_TIP_CAL_LEFT).
 *
 * @param  [device] [radioDevice_t] sprawdzana wartość
 *
 * @return [bool] true - RADIO_DEVICE_SETUP_FIRST <= device <
 * 			RADIO_DEVICE_SETUP_END; false - w każdym innym przypadku
 * 			(także RADIO_DEVICE_NONE i RADIO_DEVICE_SETUP_END)
 *
 * @note   constexpr - liczona podczas kompilacji, gdy argument jest
 * 			stałą (można użyć w static_assert), albo zwyczajnie w czasie
 * 			pracy programu, gdy argument jest zmienną. Bez efektów
 * 			ubocznych, bezpieczna z każdego tasku i przerwania.
 *******************************************************************/

/********************************************************************
 * @brief  radioDeviceEnumToName::isAudio() - czy wartość jest
 * 			urządzeniem grupy AUDIO (źródło dźwięku: FM, DAB+, AM,
 * 			Bluetooth, USB, SD, Aux).
 *
 * PO CO: zabezpieczenie miejsc, które przyjmują TYLKO źródło dźwięku:
 * - odczyt enuma (np. z NVS) przed szukaniem pozycji węzła audio -
 *   tylko źródło dźwięku, nie peryferia / konfiguracja / MainMenu,
 * - odczyt ostatniego urządzenia z NVS - wartość spoza AUDIO (pusty /
 *   uszkodzony NVS, urządzenie usunięte z firmware) -> urządzenie
 *   domyślne (KONTEKST_NVS_ZAPISYWANIE_USTAWIEN.md 2.6),
 * - budowanie listy urządzeń audio.
 *
 * @param  [device] [radioDevice_t] sprawdzana wartość
 *
 * @return [bool] true - RADIO_DEVICE_AUDIO_FIRST <= device <
 * 			RADIO_DEVICE_AUDIO_END; false - w każdym innym przypadku
 * 			(także RADIO_DEVICE_NONE i RADIO_DEVICE_AUDIO_END)
 *
 * @note   RADIO_DEVICE_AUDIO_FIRST == RADIO_DEVICE_FM - pierwsze
 * 			urządzenie grupy, więc true. constexpr - jak isSetup().
 *******************************************************************/

/********************************************************************
 * @brief  radioDeviceEnumToName::isPeriphery() - czy wartość jest
 * 			pozycją grupy PERIPHERY (peryferia / korektor - menu
 * 			klawisza EQU).
 *
 * PO CO: jak isAudio(), dla listy peryferiów - budowanie listy,
 * rozpoznanie grupy po wartości (led3, logi).
 *
 * @param  [device] [radioDevice_t] sprawdzana wartość
 *
 * @return [bool] true - RADIO_DEVICE_PERIPHERY_FIRST <= device <
 * 			RADIO_DEVICE_PERIPHERY_END; false - w każdym innym
 * 			przypadku (także RADIO_DEVICE_NONE i RADIO_DEVICE_PERIPHERY_END)
 *
 * @note   RADIO_DEVICE_PERIPHERY_FIRST == RADIO_DEVICE_ANTENA -
 * 			true. constexpr - jak isSetup().
 *******************************************************************/

/********************************************************************
 * @brief  radioDeviceEnumToName::isMenuRoot() - czy wartość jest
 * 			węzłem MainMenu (RADIO_DEVICE_MAIN_MENU_ROOT).
 *
 * PO CO: MainMenu nie jest urządzeniem audio ani peryferium (nie
 * należy do grupy) - rozpoznanie węzła głównego menu (klawisze
 * główne) po wartości, np. w logach.
 *
 * @param  [device] [radioDevice_t] sprawdzana wartość
 *
 * @return [bool] true - device == RADIO_DEVICE_MAIN_MENU_ROOT
 * 			(UINT16_MAX); false - w każdym innym przypadku
 *
 * @note   Pojedyncza wartość, nie zakres. constexpr - jak isSetup().
 * 			Kontrole static_assert (za klasą w .h): ROOT == UINT16_MAX,
 * 			poza wszystkimi grupami, objęty przez isDevice().
 *******************************************************************/

/********************************************************************
 * @brief  radioDeviceEnumToName::isDevice() - czy wartość jest
 * 			urządzeniem / pozycją menu którejkolwiek grupy (SETUP,
 * 			AUDIO, PERIPHERY) lub węzłem MainMenu.
 *
 * PO CO: jedno sprawdzenie "to jest prawdziwe urządzenie" dla:
 * - getDeviceEnumAndName() - opis nieprawidłowej wartości w komunikacie,
 * - każdego miejsca, które dostaje radioDevice_t z zewnątrz (kolejka,
 *   NVS) i musi odrzucić wartość nieprawidłową.
 *
 * @param  [device] [radioDevice_t] sprawdzana wartość
 *
 * @return [bool] true - isSetup() || isAudio() || isPeriphery() ||
 * 			isMenuRoot();
 * 			false - RADIO_DEVICE_NONE, RADIO_DEVICE_SETUP_END,
 * 			RADIO_DEVICE_AUDIO_END, RADIO_DEVICE_PERIPHERY_END
 * 			i każda wartość spoza grup (np. 500, 2500)
 *
 * @note   Znaczniki *_FIRST są równe pierwszemu urządzeniu grupy -
 * 			dla nich true (to poprawne urządzenia). constexpr - jak
 * 			isSetup(). Nowa grupa w enumie = dopisać jej isXxx() w .h
 * 			i tutaj.
 *******************************************************************/


/********************************************************************
 * @brief  radioDeviceEnumToName::getGroupName() - nazwa grupy, do
 * 			której należy wartość (tylko do logów).
 *
 * PO CO: logi listy menu (myList: przełączanie, printList,
 * printCurrent) pokazują, w którym menu jest węzeł ("Exit from Audio
 * inMenuNodeIndex 4: Bluetooth (enum: 1003)") - myList nie wie, którą
 * listą jest; grupa wynika z samego enuma. Nazwy grup w jednym
 * miejscu (jak nazwy urządzeń w getDeviceEnumAndName()).
 *
 * @param  [device] [radioDevice_t] sprawdzana wartość
 *
 * @return [const char*] "Audio" / "Periphery" / "Setup" / "MainMenu";
 * 			"?" - NONE, *_END, wartość spoza grup (bez assert - tylko log)
 *
 * @note   constexpr - jak isSetup(); stały tekst we flash, nigdy nullptr.
 * 			Nowa grupa w enumie = dopisać jej nazwę tutaj i w .h.
 *******************************************************************/


/*===================================================================
 * FUNKCJE ZDEFINIOWANE W .cpp
 *===================================================================*/

/********************************************************************
 * @brief  Urządzenie: enum + nazwa (radioDeviceNameEnum_t) - jedyne
 * 			miejsce, gdzie są nazwy urządzeń.
 *
 * PO CO: funkcje, które potrzebują enuma (tożsamość: porównania np.
 * guard led3, NVS, wybór urządzenia) i / lub nazwy (logi), dostają
 * jedną strukturę i biorą z niej, co potrzebują. enumVal = parametr
 * device (nie wpisywany drugi raz) - para zawsze zgodna. Jedna
 * funkcja w .cpp = każdy tekst w programie raz.
 *
 * @param  [device] [radioDevice_t] urządzenie
 *
 * @return [radioDeviceNameEnum_t] {device, nazwa} przez wartość (8 B);
 * 			dla wartości nieprawidłowej {device, "?"} (tylko gdy assert
 * 			wyłączony - NDEBUG)
 *
 * @note   switch BEZ default + -Wswitch jako błąd (#pragma niżej):
 * 			nowe urządzenie w enumie bez swojego case = błąd kompilacji
 * 			("enumeration value ... not handled in switch").
 * 			Znaczniki *_FIRST nie mają case - ta sama wartość co pierwsze
 * 			urządzenie grupy (powtórzony case = błąd kompilacji).
 * @note   RADIO_DEVICE_NONE / *_END / wartość spoza enuma (np. liczba
 * 			z uszkodzonego NVS) - komunikat feedPrintf na UART, potem
 * 			assert(0) (własny __assert_func w printfRedirect.c obniża
 * 			priorytet taska - komunikat zostanie wypisany). Kontrola
 * 			znaczników tylko w czasie pracy - parametr funkcji nie jest
 * 			stałą dla static_assert (sztuczka GCC __builtin_constant_p
 * 			nie działa przy -O0 / Debug - sprawdzone).
 * @note   Typ zwracany w definicji poniżej z pełną nazwą
 * 			(radioDeviceEnumToName::radioDeviceNameEnum_t) - stoi przed
 * 			"radioDeviceEnumToName::", więc kompilator nie zna jeszcze
 * 			zagnieżdżonej struktury.
 * @warning Zwracać / przechowywać PRZEZ WARTOŚĆ - wskaźnik na wynik
 * 			(obiekt tymczasowy) = wskaźnik na nieistniejącą pamięć.
 * @warning Porównywać enumVal, nie adresy pName.
 * @warning Woła feedPrintf przy błędzie - nie używać z przerwania.
 *******************************************************************/
#pragma GCC diagnostic push				//zapamiętanie bieżących ustawień ostrzeżeń kompilatora (przywraca je pop za funkcją)
#pragma GCC diagnostic error "-Wswitch"	//brak case dla wartości enuma = błąd kompilacji (tylko w tej funkcji)
radioDeviceEnumToName::radioDeviceNameEnum_t radioDeviceEnumToName::getDeviceEnumAndName(radioDevice_t device) {
	switch (device) {
	//--- SETUP ---
	case RADIO_SETUP_USER_REGION:		return {device, "Setup: Region"};
	case RADIO_SETUP_TIP_CAL_LEFT:		return {device, "Setup: Tip calibration Left"};
	case RADIO_SETUP_TIP_CAL_RIGHT:		return {device, "Setup: Tip calibration Right"};
	case RADIO_SETUP_BACKLIGHT:			return {device, "Setup: Backlight"};
	//--- AUDIO ---
	case RADIO_DEVICE_FM:				return {device, "FM"};
	case RADIO_DEVICE_DAB_PLUS:			return {device, "DAB+"};
	case RADIO_DEVICE_AM:				return {device, "AM"};
	case RADIO_DEVICE_BLUETOOTH:		return {device, "Bluetooth"};
	case RADIO_DEVICE_USB:				return {device, "USB"};
	case RADIO_DEVICE_SD:				return {device, "SD"};
	case RADIO_DEVICE_AUX:				return {device, "Aux"};
	//--- PERIPHERY ---
	case RADIO_DEVICE_ANTENA:			return {device, "Antena"};
	case RADIO_DEVICE_TREBLE:			return {device, "Treble"};
	case RADIO_DEVICE_MIDDLE:			return {device, "Middle"};	//dawniej "Midle"
	case RADIO_DEVICE_BASS:				return {device, "Bass"};
	case RADIO_DEVICE_SUBWOOFER:		return {device, "Subwoofer"};
	case RADIO_DEVICE_LH_BOOST:			return {device, "L_H_Boost"};
	case RADIO_DEVICE_LEFT_RIGHT:		return {device, "Left<->Right"};
	case RADIO_DEVICE_FRONT_REAR:		return {device, "Front<->Rear"};
	case RADIO_DEVICE_BACKLIGHT:		return {device, "Backlight"};
	case RADIO_DEVICE_TIP_CAL_LEFT:		return {device, "Tip calibration Left"};
	case RADIO_DEVICE_TIP_CAL_RIGHT:	return {device, "Tip calibration Right"};
	//--- korzeń menu ---
	case RADIO_DEVICE_MAIN_MENU_ROOT:	return {device, "MainMenu: "};	//z ": " - jak dziś (logi "%s switch to ...")
	//--- znaczniki - nie są urządzeniami ---
	case RADIO_DEVICE_NONE:
	case RADIO_DEVICE_SETUP_END:
	case RADIO_DEVICE_AUDIO_END:
	case RADIO_DEVICE_PERIPHERY_END:
	//BEZ default (celowo): z default -Wswitch (błąd kompilacji, #pragma nad funkcją) nie wykryje
	//nowego urządzenia w enumie bez case; znaczniki i wartości spoza enuma (np. z NVS) obsługuje
	//kod pod switchem - komunikat UART + assert(0), czyli rolę default w czasie pracy
		break;
	}
	pPrintf->feedPrintf("radioDeviceEnumToName: invalid device %u", (unsigned int) device);	//znacznik lub wartość spoza enuma
	assert(0);
	return {device, "?"};	//tylko przy wyłączonym assert (NDEBUG)
}
#pragma GCC diagnostic pop				//przywrócenie ustawień sprzed push - "-Wswitch jako błąd" tylko dla funkcji wyżej, dalszy kod bez zmian
