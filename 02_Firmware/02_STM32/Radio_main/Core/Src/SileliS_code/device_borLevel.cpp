/*
 * device_borLevel.cpp
 *
 * BOR (Brown-Out Reset) w option bytes STM32H7.
 */

#include <SileliS_code/device_borLevel.h>
#include "main.h"	//HAL: stm32h7xx_hal_flash.h, stm32h7xx_hal_flash_ex.h; NVIC_SystemReset()
#include "myPrintfTask/myPrintfTask.h"
#include <cassert>

extern myPrintfTask *pPrintf;

/**
 * @brief Pilnuje, żeby procesor trzymał się w resecie, dopóki zasilanie nie przekroczy ok. 2,7 V.
 *
 * Fabrycznie BOR jest wyłączony: procesor startuje już przy ok. 1,7 V i nie resetuje się
 * przy przysiadzie zasilania (np. przy rozruchu na zasilaczu z ograniczeniem prądu), więc
 * może zawiesić się w nieokreślonym stanie, z którego wyprowadza go dopiero ręczny NRST.
 * Funkcja przy każdym starcie czyta BOR z option bytes; jeśli nie jest to Level 3, zapisuje
 * Level 3 (start dopiero powyżej ok. 2,7 V, reset przy spadku poniżej ok. 2,6 V) i resetuje MCU.
 *
 * @note Zapis i reset wykonują się tylko wtedy, gdy aktualny poziom jest inny niż Level 3, czyli
 *       w praktyce raz w życiu płytki. Po resecie odczyt przy starcie pokazuje już Level 3.
 * @note Reset tylko po HAL_OK z zapisu i przeładowania option bytes - przy błędzie HAL program
 *       idzie dalej bez resetu (inaczej uszkodzony kontroler flash dałby pętlę resetów).
 * @note Wołać po SystemClock_Config(), przed inicjalizacją peryferiów - brak komunikatów
 *       (UART jeszcze nie działa); aktualny poziom wypisuje printBorLevel().
 * @note Ustawienie jest trwałe (przeżywa zanik zasilania i wgranie firmware) i odwracalne:
 *       można je zmienić w STM32CubeProgrammer (zakładka OB, BOR_LEV).
 * @note HAL_FLASHEx_OBGetConfig() przy Banks = 0 czyta tylko RDP, USER i BOR (bez WRP / PCROP).
 */
void ensureBorLevel3(void)
{
	FLASH_OBProgramInitTypeDef ob = {0};

	HAL_FLASHEx_OBGetConfig(&ob);
	if (ob.BORLevel == OB_BOR_LEVEL3)
	{
		return;							//już ustawione - normalny przypadek
	}

	ob.OptionType = OPTIONBYTE_BOR;		//zmieniamy TYLKO BOR, reszta option bytes bez zmian
	ob.BORLevel   = OB_BOR_LEVEL3;

	bool writeOk = false;
	HAL_FLASH_Unlock();
	HAL_FLASH_OB_Unlock();
	if (HAL_FLASHEx_OBProgram(&ob) == HAL_OK)
	{
		if (HAL_FLASH_OB_Launch() == HAL_OK)
		{
			writeOk = true;
		}
	}
	HAL_FLASH_OB_Lock();
	HAL_FLASH_Lock();

	if (writeOk == true)
	{
		NVIC_SystemReset();				//czysty start już z BOR 2.7 V - nie wraca
	}
}

/**
 * @brief Wypisuje na konsolę aktualny poziom BOR odczytany z option bytes.
 *
 * Pozwala przy każdym starcie sprawdzić w logu, czy płytka ma ustawiony BOR Level 3
 * (ensureBorLevel3() działa przed UART i niczego nie wypisuje).
 * Przykład: "BOR level: 3 (2.7 V)".
 *
 * @note Wołać dopiero po utworzeniu obiektu logów (pPrintf) w tasksFunctions.cpp.
 * @note Kontekst jak feedPrintf: task (albo przed startem schedulera), NIE z przerwania.
 */
void printBorLevel(void)
{
	assert(!(pPrintf == nullptr));

	FLASH_OBProgramInitTypeDef ob = {0};
	HAL_FLASHEx_OBGetConfig(&ob);

	unsigned int levelNumber = 0;
	const char *levelVoltage = "";
	switch (ob.BORLevel)
	{
	case OB_BOR_LEVEL0:
		levelNumber = 0;
		levelVoltage = "OFF, POR 1.6 V";
		break;
	case OB_BOR_LEVEL1:
		levelNumber = 1;
		levelVoltage = "2.1 V";
		break;
	case OB_BOR_LEVEL2:
		levelNumber = 2;
		levelVoltage = "2.4 V";
		break;
	case OB_BOR_LEVEL3:
		levelNumber = 3;
		levelVoltage = "2.7 V";
		break;
	default:
		levelNumber = (unsigned int) ob.BORLevel;
		levelVoltage = "unknown";
		break;
	}

	pPrintf->feedPrintf("BOR level: %u (%s)", levelNumber, levelVoltage);
}
