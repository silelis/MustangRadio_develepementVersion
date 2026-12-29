/*
 * comunication_esp32Link.h
 *
 * Łącze STM32 <-> ESP32 po stronie STM32: synchronizacja (SYNC) i
 * keep-alive, stan łącza DOWN/UP, wykrywanie restartu ESP32.
 * Wydzielone z esp32_i2cComunicationDriver (krok R1, 2026-12-06) -
 * driver zostaje transportem (wysyłka / odbiór ramek), ta klasa
 * odpowiada za stan łącza.
 *
 * Opis całego mechanizmu (role, ramki, boot ID, maszyny stanów obu
 * stron, bramki, pData, odtworzenie stanu, scenariusze, czasy, logi):
 * comunicationLink.h (wspólny z ESP32, katalog common/comunicationProtocol).
 */

#ifndef INC_SILELIS_CODE_COMUNICATION_ESP32LINK_H_
#define INC_SILELIS_CODE_COMUNICATION_ESP32LINK_H_

#include <SileliS_code/enums_structs/comunication_esp32Link_enums_structs.h>
																	//typy klasy
#include "FreeRTOS.h"
#include "event_groups.h"											//grupa zdarzeń stanu łącza (I2C_LINK_UP_BIT)
#include "comunicationProtocol.h"									//i2cFrame_system, SYSTEM_I2C_*, i2cFrame_transmitQueue
#include "comunicationLink.h"										//opis mechanizmu, I2C_LINK_UP_BIT
#include "i2c_slave_master_queueClass.h"							//i2cQueue4DynamicData - kolejka TX transportu

class esp32_i2cComunicationDriver;									//transport (comunication_esp32i2cComunicationDriver.h) - tylko wskaźnik, include
																	//w .cpp

/********************************************************************
 * @brief  Łącze z ESP32 (strona STM32 - inicjuje SYNC i KEEPALIVE)
 *
 * Jeden obiekt (static w initTaskFunctions(), wskaźnik pESP32Link w
 * tasksFunctions.cpp). Kto czego używa:
 * - task i2cLink: supervise() co I2C_LINK_SYNC_PERIOD_MS,
 * - transport (esp32_i2cComunicationDriver): isUp() w bramkach,
 *   setDown() przy błędzie transportu, SystemFrameParser() dla ramek
 *   I2C_COMMAND_GROUP_SYSTEM (task parsera).
 * Ramki SYNC / KEEPALIVE idą przez kolejkę TX transportu (task TX).
 * Przy przejściu w DOWN obiekt każe transportowi skasować zaległe
 * impulsy INT (discardPendingInterruptRequests).
 *******************************************************************/
//Enumy i struktury: comunication_esp32Link_enums_structs.h - są częścią klasy.
class esp32Link : public esp32LinkTypes {
public:
	esp32Link(i2cQueue4DynamicData *pointer_to_transmitQueue,
			esp32_i2cComunicationDriver *pointer_to_esp32Driver);
	void supervise(void);											//nadzór łącza - jeden krok maszyny stanów, wywoływany co I2C_LINK_SYNC_PERIOD_MS
																	//przez task i2cLink (DOWN: SYNC, UP: KEEPALIVE)
	bool isUp(void);												//true: łącze z esp32 UP (bramki transportu, supervise)
	void setDown(const char *reason);								//przejście łącza w DOWN (błąd transportu, brak keep-alive, restart esp32) - log
																	//tylko przy zmianie stanu
	void reportRxCrcOk(void);										//S4b3b: ramka od esp32 z poprawnym CRC - zerowanie licznika błędów CRC z rzędu
	void reportRxCrcError(void);									//S4b3b: ramka od esp32 z błędnym CRC - log z licznikiem;
																	//I2C_LINK_CRC_ERRORS_TO_DOWN z rzędu -> DOWN
	void SystemFrameParser(i2cFrame_transmitQueue receivedFrame);	//ramki I2C_COMMAND_GROUP_SYSTEM z esp32 (po CRC, z parseReceivedData) - switch po
																	//podkomendzie

private:
	const char *TAG = "ESP32 link log:";
	i2cLinkControl i2cLink;											//stan łącza z esp32
	i2cQueue4DynamicData *pTransmitQueue;							//kolejka TX transportu (pi2cMaster->getTransmitQueue()) - ramki SYNC / KEEPALIVE
	esp32_i2cComunicationDriver *pESP32Driver;						//transport - adres slave esp32, kasowanie zaległych INT przy DOWN
	uint16_t generateBootId(void);									//boot ID STM32 z RNG (przy błędzie RNG - z SysTick)
	BaseType_t sendSystemFrame(uint8_t systemSubcommand);			//wysyła do esp32 ramkę SYSTEM z danymi łącza (SYNC, KEEPALIVE) przez kolejkę TX
	void handleSyncAck(i2cFrame_system *systemFrame);				//SYSTEM_I2C_SYNC_ACK - zapamiętanie boot ID esp32, przejście w UP, odtworzenie
																	//stanu bieżącego urządzenia
	void handleKeepaliveAck(i2cFrame_system *systemFrame);			//SYSTEM_I2C_KEEPALIVE_ACK - zerowanie braków, wykrycie restartu esp32
	void checkDownTooLong(void);									//S4c: łącze DOWN dłużej niż I2C_LINK_DOWN_TO_POWER_OFF_MS -> Debug: log, Release:
																	//zlecenie power off (opis w .cpp)
};

#endif /* INC_SILELIS_CODE_COMUNICATION_ESP32LINK_H_ */
