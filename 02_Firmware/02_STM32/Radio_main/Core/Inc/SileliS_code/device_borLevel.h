/*
 * device_borLevel.h
 *
 * BOR (Brown-Out Reset) w option bytes - procesor trzymany w resecie, dopóki VDD < ok. 2,7 V.
 * Opis w device_borLevel.c.
 */
#ifndef INC_SILELIS_CODE_DEVICE_BORLEVEL_H_
#define INC_SILELIS_CODE_DEVICE_BORLEVEL_H_

#ifdef __cplusplus
extern "C" {
#endif

void ensureBorLevel3(void);	//ustawia BOR Level 3 w option bytes, zapis + reset MCU tylko gdy inny; wołać po SystemClock_Config()
void printBorLevel(void);	//wypisuje aktualny poziom BOR przez feedPrintf; wołać po utworzeniu pPrintf

#ifdef __cplusplus
}
#endif

#endif /* INC_SILELIS_CODE_DEVICE_BORLEVEL_H_ */
