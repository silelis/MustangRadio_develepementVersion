/*
 * hwConfig.h
 *
 *  Created on: Jul 10, 2024
 *      Author: dbank
 */

#ifndef INC_HWCONFIG_HWCONFIG_H_
#define INC_HWCONFIG_HWCONFIG_H_

#define FW_VERSION 0.1
#define I2C_STM32_TO_ESP32_ROLE_MASTER

#define PERIPHERY_MENU_TIMEOUT_TASK_DELAY	2000
#define ESP_I2C_BUS_DELAY					7	//[ms] przerwa po transmisji do ESP32 na ponowne uzbrojenie odbioru (dobrane doświadczalnie; okno ESP32 do 1 ticku = 10 ms - KONTEKST 3.5; zmniejszać dopiero po wymuszeniu przełączenia zadania w callbacku ESP32)
#define I2C_MASTER_STALL_TIMEOUT_MS			50		//[ms] i2cMaster::waitForTransferEnd(): transmisja i2c nie skończyła się w tym czasie -> diagnostyka (stan HAL, ISR, piny SCL/SDA, licznik DMA) + i2cErrorHandler(I2C_ERR_STALL) -> odzyskanie magistrali; ramka (max 32 B) trwa kilka ms
#define I2C_MASTER_NACK_RETRIES				3		//ile razy i2cMaster ponawia transmisję po NACK (slave nie potwierdził) - potem HAL_ERROR dla drivera urządzenia
#define I2C_MASTER_NACK_RETRY_DELAY_MS		2		//[ms] przerwa przed ponowieniem po NACK
#define I2C_BUS_RECOVERY_HALF_PERIOD_MS		1		//[ms] pół okresu zegara SCL przy odzyskiwaniu magistrali (i2cBusRecovery: 9 impulsów SCL + STOP na pinach jako GPIO)
#define I2C_DEVICE_READY_TIMEOUT_MS			2		//[ms] limit pojedynczego pingu w i2cMaster::isDeviceReady() (sam adres przy 100/400 kHz to < 0,1 ms)
#define I2C_LINK_SYNC_PERIOD_MS				1000	//[ms] okres nadzoru łącza z ESP32 (task i2cLink): łącze DOWN -> SYNC, UP -> KEEPALIVE; musi być dłuższy niż ESP32_I2C_TX_TIMEOUT_MS - opis: comunicationLink.h
#define I2C_LINK_KEEPALIVE_MISSES_TO_DOWN	5		//ile KEEPALIVE z rzędu bez KEEPALIVE_ACK -> łącze DOWN (~5 s przy I2C_LINK_SYNC_PERIOD_MS)
#define I2C_LINK_DOWN_TO_POWER_OFF_MS		30000	//[ms] S4c: łącze z ESP32 DOWN nieprzerwanie tyle -> Release: power off radia (radioPowerOff przez klawisz wirtualny ESP32_LINK_LOST_POWER_OFF_VIRTUAL_KEYBOARD); Debug (DEBUG): tylko log - wgrywanie / debug ESP32 nie wyłącza radia
#define POWER_OFF_TX_EMPTY_TIMEOUT_MS		1000	//[ms] radioPowerOff(): najdłuższe czekanie na pustą kolejkę TX I2C (ramki z DestroyInit) - potem wyłączenie mimo to (log)
#define MENU_KBRD_QUEUE_PARSER_TIMEOUT_MS	50		//[ms] parser: najdłuższe czekanie na miejsce w kolejce klawiszy menu - potem klawisz gubiony + log (parser nie blokuje łącza ESP32)
#define POWER_OFF_FLUSH_DELAY_MS			100		//[ms] radioPowerOff(): po zakończeniu wysyłki I2C - ESP32 przetwarza ostatnią ramkę (diody, BT off), task printf wypisuje logi
#define POWER_OFF_GPIO_RELEASE_MS			2000	//[ms] radioPowerOff(): po tym czasie PA0 wraca na Low (STM32 zasilany z USB) - inaczej Power ON nie włączy przekaźnika; ta sama wartość w ESP32 (chip_config_ESP32_WROOM32D_DEVBOARD.h)
#define PRINTF_FEED_TIMEOUT_MS				700		//[ms] myPrintfTask::feedPrintf (klasa wspólna z ESP32): najdłuższe czekanie na miejsce w kolejce logów - potem log pominięty i liczony (jak dotąd 700 ms)
#define BT_AUDIO_OFF_HIGHZ_WAIT_MS			3000	//[ms] radioMenuAudioBluetooth_DestroyInit: najdłuższe czekanie na potwierdzenie high-Z pinów I2S ESP32 po BT Off (zwykle ~0,5 s; odpytywanie co BT_AUDIO_OFF_HIGHZ_POLL_MS); potem log i następne źródło (łącze DOWN: ESP32 sam robi Off)
#define BT_AUDIO_OFF_HIGHZ_POLL_MS			20		//[ms] okres odpytywania stanu pinów I2S ESP32 w czekaniu na high-Z
#define MEDIA_DETECT_PERIOD_MS				250		//[ms] okres taska mediaDetect (nośniki USB / SD): wykrycie włożenia / wyjęcia, obsługa błędów FatFs (KONTEKST_MP3.md 9.2 A); od niego zależy też SD_TIMEOUT (9.3)
#define MEDIA_DETECT_DEBOUNCE_MS			500		//[ms] tyle czasu stan pinu detekcji karty SD musi być stabilny (eliminacja drgań styków) - wielokrotność MEDIA_DETECT_PERIOD_MS
//PAMIĘĆ BEZ CACHE - dla każdego bufora, którego używa DMA (KONTEKST_MP3.md 9.8).
//DLACZEGO: DMA czyta i pisze prosto w RAM, a procesor przez cache, i nic nie pilnuje zgodności. Z cache procesor czytałby stare
//dane po odczycie z karty, a DMA wysyłałoby stare próbki do I2S. Bez cache obie strony widzą to samo.
//Pamięć, której DMA nie dotyka (dekoder, PCM, stosy), zostaje w zwykłym RAM - z cache, bo tam procesor zyskuje najwięcej.
#define DMA_NOCACHE		__attribute__((section(".dma_nocache"), aligned(32)))	//bufor DMA w RAM_DMA (region MPU bez cache); NIE zerowany przy starcie; rozmiar - wielokrotność 32 B (linia cache)



#endif /* INC_HWCONFIG_HWCONFIG_H_ */
