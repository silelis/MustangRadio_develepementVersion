#pragma once
/*---------------------------------------------------------------
 * i2c_link_stm32.h
 *
 * Łącze STM32 <-> ESP32 po stronie ESP32: odpowiedzi na SYNC i
 * KEEPALIVE, stan łącza DOWN/UP, wykrywanie restartu STM32, liczniki
 * ramek odrzuconych przez bramkę i błędów wysyłki.
 * Wydzielone z i2cEngin_slave (krok R2, 2026-12-06) - i2cEngin_slave
 * zostaje transportem (wysyłka / odbiór ramek), ta klasa odpowiada za
 * stan łącza.
 *
 * Opis całego mechanizmu (role, ramki, boot ID, maszyny stanów obu
 * stron, bramki, pData, odtworzenie stanu, scenariusze, czasy, logi):
 * common/comunicationProtocol/comunicationLink.h (wspólny ze STM32).
 *---------------------------------------------------------------*/

#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"	// grupa zdarzeń stanu łącza (I2C_LINK_UP_BIT)
#include "freertos/timers.h"		// timer keep-alive (DOWN po braku KEEPALIVE od STM32)
#include "common/comunicationProtocol/comunicationProtocol.h"	// i2cFrame_system, SYSTEM_I2C_*, i2cFrame_transmitQueue
#include "common/comunicationProtocol/comunicationLink.h"		// opis mechanizmu, I2C_LINK_UP_BIT

#define I2C_LINK_DROPPED_LOG_PERIOD_MS	1000		// [ms] bramka łącza: podsumowanie odrzuconych ramek na UART najwyżej raz na ten okres
#define I2C_LINK_DOWN_CAROUSEL_STEP_MS	500			// [ms] karuzela DOWN (downLedsTask): co tyle zmiana koloru diody error (R -> G -> B -> biały)
#define I2C_LINK_KEEPALIVE_TIMEOUT_MS	5000		// [ms] brak SYNC / KEEPALIVE od STM32 przez ten czas -> łącze DOWN (STM32 wysyła KEEPALIVE co I2C_LINK_SYNC_PERIOD_MS = 1 s - 5 braków, jak po stronie STM32)
#define I2C_LINK_TX_ERRORS_TO_DOWN		7			// S4b3a: tyle błędów / timeoutów wysyłki do STM32 z rzędu -> łącze DOWN (STM32 nie czyta ramek ESP32, choć KEEPALIVE dochodzi) -> resync; bez powrotu: STM32 power off po 30 s (Release), ESP32 karuzela + power off na długie POWER

class i2cEngin_slave;	// transport (i2c_engine_slave.h) - tylko wskaźnik, include w .cpp

/*---------------------------------------------------------------
 * Łącze ze STM32 (strona ESP32 - tylko odpowiada na SYNC i
 * KEEPALIVE, nigdy sama nie zaczyna synchronizacji).
 * Jeden obiekt (static w taskFunctionsStaticHandlersInit(), wskaźnik
 * p_stm32Link w tasksFunctions.cpp). Kto czego używa:
 *  - parser ramek (i2cReceivedDataParser): SystemFrameParser() dla
 *    ramek I2C_COMMAND_GROUP_SYSTEM,
 *  - transport (i2cEngin_slave): isUp() w bramce wysyłki,
 *    reportDroppedFrame() dla ramek odrzuconych w DOWN,
 *    reportTxSuccess() / reportTxError() po każdej wysyłce,
 *    isKeepaliveFrame() do wyciszenia logów DIAG,
 *  - app_main: waitForUp() przed startem BT.
 * Odpowiedzi SYNC_ACK / KEEPALIVE_ACK idą przez kolejkę TX transportu
 * (i2cSendDataToTransisionQueue).
 *---------------------------------------------------------------*/
class stm32Link
{
public:
	stm32Link(i2cEngin_slave *pointer_to_i2cSlave);
	void SystemFrameParser(i2cFrame_transmitQueue *systemFrameData);	// ramki I2C_COMMAND_GROUP_SYSTEM od STM32 (po CRC) - switch po podkomendzie
	bool isUp(void);			// true: łącze ze STM32 UP (bit I2C_LINK_UP_BIT)
	void reportRxCrcOk(void);		// S4b3b: ramka od STM32 z poprawnym CRC - zerowanie licznika błędów CRC z rzędu
	void reportRxCrcError(void);	// S4b3b: ramka od STM32 z błędnym CRC - log z licznikiem; I2C_LINK_CRC_ERRORS_TO_DOWN z rzędu -> DOWN
	void waitForUp(void);		// task śpi, aż łącze ze STM32 będzie UP (np. start BT w app_main)
	void reportDroppedFrame(uint8_t frameGroup);	// bramka transportu odrzuciła ramkę (łącze DOWN) - licznik + podsumowanie co I2C_LINK_DROPPED_LOG_PERIOD_MS
	void reportTxSuccess(const void *frame, size_t frameSize);	// udana wysyłka do STM32 (STM32 odczytał ramkę) - koniec serii błędów; odczytany SYNC_ACK przy syncAckPending -> UP (opis w .cpp)
	uint8_t reportTxError(void);	// timeout / błąd wysyłki do STM32 - zwraca liczbę błędów z rzędu (do logu transportu); >= I2C_LINK_TX_ERRORS_TO_DOWN -> DOWN
	static bool isKeepaliveFrame(const void *frame, size_t frameSize);	// ramka SYSTEM KEEPALIVE / KEEPALIVE_ACK - pomijana w logach DIAG (opis w .cpp)

private:
	// stan łącza ze STM32 - opis mechanizmu: comunicationLink.h
	struct i2cLinkControl {
		uint16_t ownBootId = 0;		// boot ID ESP32 - esp_random() w konstruktorze, stały do restartu
		uint16_t peerBootId = 0;	// boot ID STM32 z ostatniego SYNC (0 = jeszcze nieznany)
		EventGroupHandle_t linkEvents = nullptr;	// stan łącza: bit I2C_LINK_UP_BIT (DOWN = bit skasowany) - tworzona w konstruktorze
		uint8_t txErrorsInRow = 0;			// kolejne błędy/timeouty wysyłki do STM32 (zerowany po udanej wysyłce); >= I2C_LINK_TX_ERRORS_TO_DOWN -> DOWN (STM32 nie czyta ramek ESP32)
		volatile bool syncAckPending = false;	// S4b3a: SYNC odebrany w DOWN, SYNC_ACK wysłany - UP dopiero po ODCZYCIE SYNC_ACK przez STM32 (reportTxSuccess); task parsera ustawia, task wysyłki kasuje
		uint8_t rxCrcErrorsInRow = 0;	// S4b3b: ramki od STM32 z błędnym CRC z rzędu (task parsera); poprawna ramka zeruje
		uint16_t droppedFrames = 0;			// ramki odrzucone przez bramkę (łącze DOWN) od ostatniego podsumowania na UART
		uint8_t droppedLastGroup = 0;		// commandGroup ostatniej odrzuconej ramki (do podsumowania)
		TickType_t droppedLogTick = 0;		// tick ostatniego podsumowania odrzuconych ramek
		TimerHandle_t keepaliveTimer = nullptr;	// timer jednorazowy I2C_LINK_KEEPALIVE_TIMEOUT_MS - start / restart przy każdym SYNC i KEEPALIVE, po upływie: łącze DOWN (keepaliveTimeoutCallback)
	};
	const char *TAG = "STM32 link log:";
	i2cLinkControl i2cLink;
	i2cEngin_slave *pI2cSlave;		// transport - wysyłka SYNC_ACK / KEEPALIVE_ACK (i2cSendDataToTransisionQueue)
	void handleSync(i2cFrame_system *systemFrame);		// SYSTEM_I2C_SYNC od STM32 - boot ID STM32, przejście w UP, odpowiedź SYNC_ACK
	void handleKeepalive(i2cFrame_system *systemFrame);	// SYSTEM_I2C_KEEPALIVE od STM32 - odpowiedź KEEPALIVE_ACK
	void printDroppedSummary(void);	// wypisuje podsumowanie ramek odrzuconych przez bramkę i zeruje licznik
	BaseType_t sendSystemFrame(uint8_t systemSubcommand, uint16_t echoBootId);	// wysyła do STM32 ramkę SYSTEM z danymi łącza (SYNC_ACK, KEEPALIVE_ACK)
	void setDown(const char *reason);	// przejście łącza w DOWN (brak KEEPALIVE od STM32) - log tylko przy zmianie stanu
	void keepaliveTimerRestart(void);	// start / restart timera keep-alive (handleSync, handleKeepalive)
	static void keepaliveTimeoutCallback(TimerHandle_t timer);	// upływ timera keep-alive (task timerów FreeRTOS) -> setDown
	static void downLedsTask(void *thisLink);	// task karuzeli DOWN na diodach (S4b2): source / equaliser zgaszone, error R -> G -> B -> biały (opis w .cpp)
};
