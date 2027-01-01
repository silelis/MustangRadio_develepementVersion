#pragma once
#include "inttypes.h"

#define LED_DISPLAY_LEDS_QUANTITY	11	//podświetlenie + 3 diody sygnalizacyjne; ich pozycje na taśmie: chip_config ESP32 (LED_..._POSITION_IN_WIRE)
struct ws2812Color {
	uint8_t red;
	uint8_t green;
	uint8_t blue;
};

struct colorSet {
	struct ws2812Color primary;
	struct ws2812Color secondary;
};

//#define	BACKLIGHT_LED_FROM	0
//#define	BACKLIGHT_LED_TO	LED_DISPLAY_LEDS_QUANTITY-3

struct hmiLeds {//struktura zawierająca informacje o stanie ledów wykorzystywana podczas komunikacji między master a slave
	colorSet sourceLed;
	colorSet equaliserLed;
	colorSet errorLed;
};

union keyboardUnion {
	//input (pierwszy bajt) - źródło klawisza: HMI_INPUT_BUTTON 'b', HMI_INPUT_BUTTON_LONG_AND_PRESSED 'B', HMI_INPUT_VOLUME 'v',
	//HMI_INPUT_EQUALISER 'e' - z klawiatury ESP32; HMI_INPUT_VIRTUAL 'N' - klawisz WIRTUALNY STM32 (wkładany do kolejki menu przez
	//sam STM32, np. ESP32_LINK_RESTORED_VIRTUAL_KEYBOARD; nigdy z ESP32) - opis w comunicationProtocol.h przy HMI_INPUT_*
	char array[2];//daje możliwośc odczytania danych jako zwykła tabele char (niezależnie czy są to dane z klawiatury czy enkodera)
	struct //charUint8
	{
		char input;	//informacja, z którego enkodera pochodzą dane (głośnośc czy equalizer)
		int8_t value;		//informacja na temat kierunku rotacji prawo / lewo
	} encoderValue;	//daje możliwość łatwego zapisania/odczytu danych dla enkoderów

	struct //charInt8
	{
		char input;	//zzakodowana ba bitach informacja o tym, który przycisk został wciśnięty i o tym, że nastąpił long press
		uint8_t value;		//informacja, że dane pochodzą z przycisków
	} kbrdValue;//daje możliwość łatwego zapisania/odczytu danych dla klawiatury
};

typedef float StepperPositionInPercents;

struct stepperMotorStruct {
	uint8_t stepperSubcommand;
	union {
		bool stepperCalibration;		//MOTOR_SUBCOMMAND_CALIBRATION
		uint16_t gotoPosition;//MOTOR_SUBCOMMAND_GOTO_ABSOLUT, MOTOR_SUBCOMMAND_GOTO_IN_BOARDERS - position to which motor should move
		int32_t moveBy;	//												 direction -  0 negative move, 1 positive move
		StepperPositionInPercents percents;	//MOTOR_SUBCOMMAND_PERCENTS_ABSOLUT, MOTOR_SUBCOMMAND_PERCENTS_BOARDER
		uint8_t radioRestartCountdown;
	} stepperUnion;
};

typedef enum : uint8_t {	//: uint8_t - enum przesyłany po I2C musi mieć 1 B na STM32 (ARM: short enums) i ESP32 (Xtensa: enum = int, 4 B)
    BT_ESP_A2D_CONNECTION_STATE_DISCONNECTED = 0, /*!< connection released  */
    BT_ESP_A2D_CONNECTION_STATE_CONNECTING,       /*!< connecting remote device */
    BT_ESP_A2D_CONNECTION_STATE_CONNECTED,        /*!< connection established */
    BT_ESP_A2D_CONNECTION_STATE_DISCONNECTING     /*!< disconnecting remote device */
}bt_onConnCallbackStats;

//typedef enum {
//    BT_ESP_A2D_AUDIO_STATE_SUSPEND = 0,           /*!< audio stream datapath suspended by remote device */
//    BT_ESP_A2D_AUDIO_STATE_STARTED,               /*!< audio stream datapath started */
//    BT_ESP_A2D_AUDIO_STATE_STOPPED = BT_ESP_A2D_AUDIO_STATE_SUSPEND,          /*!< @note Deprecated */
//    BT_ESP_A2D_AUDIO_STATE_REMOTE_SUSPEND = BT_ESP_A2D_AUDIO_STATE_SUSPEND,   /*!< @note Deprecated */
//} bt_onAudioStateCallbackStates;


typedef enum : uint8_t {	//: uint8_t - jak wyżej (rozmiar 1 B na STM32 i ESP32); max wartość 0xFF mieści się w uint8_t
    BT_ESP_AVRC_PLAYBACK_STOPPED = 0,                /*!< stopped */
    BT_ESP_AVRC_PLAYBACK_PLAYING = 1,                /*!< playing */
    BT_ESP_AVRC_PLAYBACK_PAUSED = 2,                 /*!< paused */
    BT_ESP_AVRC_PLAYBACK_FWD_SEEK = 3,               /*!< forward seek */
    BT_ESP_AVRC_PLAYBACK_REV_SEEK = 4,               /*!< reverse seek */
    BT_ESP_AVRC_PLAYBACK_ERROR = 0xFF,               /*!< error */
} bt_onAVRCPlayStatusCallback;

typedef enum : uint8_t {	//: uint8_t - jak wyżej (rozmiar 1 B na STM32 i ESP32)
    Play,
    Stop,
    Pause,
    Next,
    Previous,
    FastForward,
    Rewind,
    PlayPauseToggle,	//przełącznik play / pause (klawisz BUT3): decyduje ESP32 wg strumienia A2DP (STARTED -> pause, inaczej play); stan AVRC z telefonu niewiarygodny (po pauzie telefon zgłasza PLAYING)
}bt_AudioCommand;

typedef enum : uint8_t {	//: uint8_t - jak wyżej (rozmiar 1 B na STM32 i ESP32); stan pinów I2S ESP32 na wspólnej szynie DAC
    highZenabled,			//piny I2S w high-Z - szyna wolna, STM32 może przełączyć DAC na inne urządzenie
    i2sNotConfigured,
    i2sConfigured,
    highZdisabled
}i2sPinStates;
static_assert(sizeof(i2sPinStates) == 1, "i2sPinStates musi miec 1 B - pole ramki I2C STM32 <-> ESP32");

struct btAudioStruct{
	uint8_t btAudioSubcommand;
	union{
		bool btAudioDeviceOn_Off;									//0- bt and i2s device "off", 1 - bt and i2s device "on"
		bt_AudioCommand audioSinkCommand;								//sterowanie komendami bt (play, pause, ff, rew, etc)
		i2sPinStates highZstateState;								//przekazywanie informacji o stanie pinów i2s dopiero ak jest highZenablet to można przejśc do kolejnego urządzenia
		bt_onConnCallbackStats onConnCallbackStates;
//		bt_onAudioStateCallbackStates onAudioStateCallbackStates;
		bt_onAVRCPlayStatusCallback onAVRCPlayStatusCallbackStates;
	}btAudioUnion;
};

/*---------------------------------------------------------------
 * Dane ramek I2C_COMMAND_GROUP_SYSTEM (ramka i2cFrame_system,
 * comunicationProtocol.h) - nadzór łącza STM32 <-> ESP32 oraz
 * kolejne komendy systemowe (np. power off).
 * Budowa jak w ramkach silnika / BT: podkomenda + unia - każda
 * podkomenda ma swoje pole unii, wszystkie ramki SYSTEM mają tę
 * samą długość (sizeof(i2cFrame_system)), więc odbiorca sprawdza
 * długość raz, przed switch po podkomendzie (SystemFrameParser).
 * Opis protokołu łącza - comunicationProtocol.h, przy SYSTEM_I2C_*.
 *---------------------------------------------------------------*/
struct systemStruct {
	uint8_t systemSubcommand;	//SYSTEM_I2C_* (comunicationProtocol.h)
	union {
		struct {
			uint16_t senderBootId;	//boot ID nadawcy - losowany przy każdym starcie; zmiana = nadawca się zrestartował; 0 = "nieznany" (nigdy nie używany jako boot ID)
			uint16_t echoBootId;	//w *_ACK: senderBootId z ramki, na którą to odpowiedź (odrzucanie ACK z poprzedniej sesji); w SYNC/KEEPALIVE: ostatni znany boot ID drugiej strony (0 = nieznany)
		} linkData;					//SYSTEM_I2C_SYNC, SYSTEM_I2C_SYNC_ACK, SYSTEM_I2C_KEEPALIVE, SYSTEM_I2C_KEEPALIVE_ACK
		//kolejne komendy systemowe (np. power off) - kolejne pola unii
	} systemUnion;
};

/*---------------------------------------------------------------
 * Obsługa błędów I2C (STM32: i2cMaster::i2cErrorHandler, ESP32:
 * i2cEngin_slave::i2cErrorHandler - rola slave). Zgłaszający podaje
 * RODZAJ błędu, handler loguje go (UART), liczy i ZWRACA akcję;
 * akcję wykonuje WYWOŁUJĄCY (właściciel pData i stanu) - opis zasad:
 * KONTEKST_I2C.md, "Obsługa błędów I2C". Typy nie są przesyłane po
 * I2C (: uint8_t - jak pozostałe enumy wspólnego pliku).
 * Błędy łącza już obsługiwane przez obiekty łącza (CRC, timeouty /
 * błędy wysyłki ESP32, brak KEEPALIVE) - bez zmian, poza handlerem.
 *---------------------------------------------------------------*/
typedef enum : uint8_t {
	//szyna / transport (STM32 - master)
	I2C_ERR_NACK = 0,				//slave nie potwierdził (AF) - po I2C_MASTER_NACK_RETRIES ponowieniach: błąd transmisji
	I2C_ERR_TRANSFER,				//transmisja zakończona błędem magistrali: BERR / ARLO / OVR / DMA (szczegóły: kod HAL)
	I2C_ERR_START_BUSY,				//start transmisji: HAL_BUSY (SDA / SCL trzymane nisko albo uchwyt HAL nie READY)
	I2C_ERR_START_FAILED,			//start transmisji: HAL_ERROR (np. DMA niegotowe po poprzednim błędzie magistrali)
	I2C_ERR_STALL,					//transmisja nie skończyła się w I2C_MASTER_STALL_TIMEOUT_MS
	//protokół (dane od drugiej strony)
	I2C_ERR_RX_BAD_LENGTH,			//długość odebranej ramki (nagłówek) spoza zakresu nagłówek..I2C_FRAME_MAX_LEN
	I2C_ERR_LENGTH_GROUP_MISMATCH,	//długość ramki inna niż sizeof(ramki) jej grupy komend
	I2C_ERR_UNKNOWN_GROUP,			//nieznana / nieobsługiwana grupa komend (commandGroup)
	I2C_ERR_UNKNOWN_SUBCOMMAND,		//nieznana podkomenda w znanej grupie
	I2C_ERR_QUEUE_FULL,				//ESP32: kolejka zdarzeń odbioru pełna w przerwaniu - zdarzenie (ramka) utracone
	I2C_ERR_BAD_STATE,				//maszyna stanów odbioru / nadawania w nieoczekiwanym stanie
	//błędy programu
	I2C_ERR_TX_BAD_LENGTH,			//długość ramki do wysłania spoza zakresu (ramkę zbudował program)
	I2C_ERR_NO_MEMORY,				//brak pamięci na pData (new nothrow)
	I2C_ERR_UNKNOWN_ADDRESS,		//adres slave nieznany w kodzie (task I2C STM32)
	I2C_ERR_TYPE_COUNT				//liczba rodzajów - rozmiar tablicy liczników błędów (nie rodzaj błędu)
} i2cErrorType;

typedef enum : uint8_t {
	I2C_ERR_ACTION_RETRY = 0,		//ponowić transmisję (NACK - do I2C_MASTER_NACK_RETRIES razy)
	I2C_ERR_ACTION_DROP_FRAME,		//odrzucić ramkę (zwolnić pData), praca dalej
	I2C_ERR_ACTION_RESYNC_DEVICE,	//odrzucić ramkę + łącze z urządzeniem DOWN (ponowna synchronizacja, ReturnInit po UP)
	I2C_ERR_ACTION_BUS_RECOVERED,	//handler odzyskał magistralę (STM32: i2cBusRecovery) - transmisja przepadła: odrzucić ramkę + łącze DOWN
	I2C_ERR_ACTION_FATAL			//błąd programu - log + assert (wywołujący)
} i2cErrorAction;