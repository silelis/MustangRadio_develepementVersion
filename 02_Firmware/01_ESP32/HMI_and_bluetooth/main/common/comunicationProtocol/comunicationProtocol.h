#pragma once
#include "inttypes.h"
#ifdef  /*TOOLCHAIN_ENVIRONMENT == __esp32__ */ ESP_PLATFORM
	#include "common/comunicationStructures/comunicationStructures.h"
	#include "../../hwConfigFile.h"
#elif /*TOOLCHAIN_ENVIRONMENT == __stm32__ */ __ARM_ARCH
#include "comunicationStructures/comunicationStructures.h"
#include "hwConfigFile.h"
#else
	#error "TOOLCHAIN_ENVIRONMENT which is unknown!!!!"
#endif
#include <stdio.h>
#include <stdint.h> 

#ifdef I2C_STM32_TO_ESP32_ROLE_MASTER
struct i2cFrame_transmitQueue {
	uint8_t slaveDevice7bitAddress = 0;	//pole zawiera informację z którego urządzenia slave (ares urządzenia) pochodzą odczytane po i2c dane
	size_t dataSize = 0;//pole zawiera informację o długości przesłanych danych (m.in. na podstawie tej informacji w sposób dynamiczny tworzone są zmienne przechowujące otrzymane dane
	//UWAGA - zasada alokacji pamięci dla pData (wspólna dla STM32 i ESP32):
	// - pData ZAWSZE alokować jako tablicę char: new (std::nothrow) char[rozmiar] (STM32 i ESP32 - w ESP-IDF bez wyjątków C++ zwykłe new przy braku pamięci robi abort(), nothrow zwraca nullptr),
	//   także wtedy, gdy pod pData leży konkretna struktura, np. new (std::nothrow) char[sizeof(i2cFrame_hmiLeds)] + memcpy,
	// - NIE używać new T, new T[n], ani malloc() - pamięć zwalnia wyłącznie i2cQueue4DynamicData::QueueDeleteDataFromPointer()
	//   przez delete[] static_cast<char*>(pData), która nie zna typu danych,
	// - pData == nullptr oznacza ramkę bez danych dynamicznych (np. ramka adresowa w kolejce odczytu) - delete[] nullptr jest bezpieczne.
	void *pData = nullptr;//wskaźnik do miejsca w pamięci RAM (zarezerwowanej dynamicznie), gdzie przechowywane są otrzymane po i2c dane (inicjalizacja: ramka bez danych dynamicznych ma pData == nullptr, bezpieczne delete[] przy pełnej kolejce)
};
#else
	typedef struct i2cFrame_transmitQueue{		// nazwana struktura: anonimowy typedef z inicjalizatorami pól łamie regułę C++20 (ostrzeżenie clangd -Wnon-c-typedef-for-linkage); typ i użycie bez zmian
		size_t dataSize = 0;				//jak wyżej (inicjalizacja: ramka bez danych dynamicznych ma pData == nullptr, bezpieczne delete[] przy pełnej kolejce)
		void *pData = nullptr;				//jak wyżej
	} i2cFrame_transmitQueue;				//jak wyżej

#endif

typedef struct {
	uint8_t crcSum;		//suma kontrolna ramki (commandGroup + dataSize + dane); MUSI być pierwszym bajtem - calculate_checksum() pomija bajt 0
	uint8_t commandGroup;	//aka I2C_COMMAND_GROUP
	uint8_t dataSize;		//długość CAŁEJ ramki (nagłówek + dane) = sizeof(i2cFrame_xxx); uint8_t dla oszczędności miejsca wystarcza (ramka <= I2C_FRAME_MAX_LEN)
} i2cFrame_commonHeader;//nagłówek każdej ramki komunikacyjnej i2c pomiędzy stm32 i ESP32; same pola uint8_t - 3 B bez wypełnienia (przy size_t było 8 B), ten sam układ na STM32 i ESP32
static_assert(sizeof(i2cFrame_commonHeader) == 3, "nagłówek ramki I2C musi mieć 3 B (same pola uint8_t, bez wypełnienia)");

#define I2C_SLAVE_ADDRESS_ESP32					0x3C	//si468x 0b11001xx, TDA741x	 0b1000100, 24C16 0b1010xxx, TEA5767 0b1100000, MCP23008 0b0100xxx
#define ESP32_SLAVE_RECEIVE_BUFFER_LEN			32		//= SOC_I2C_FIFO_LEN ESP32: najdłuższa pojedyncza transmisja I2C w OBU kierunkach (STM32 <-> ESP32); obejście błędu sterownika I2C slave ESP-IDF 5.2 (opis w i2c_engine_slave.cpp); plik wspólny ze STM32 - dlatego liczba, a nie SOC_I2C_FIFO_LEN (zgodność sprawdza static_assert w i2c_engine_slave.cpp). Wartość bazowa: po zmianie IDF / FIFO zmieniać TYLKO ją
#define I2C_SLAVE_DRIVER_RECEIVE_LEN			ESP32_SLAVE_RECEIVE_BUFFER_LEN	//długość, na jaką ESP32 uzbraja odbiór w i2c_slave_receive() - nie więcej niż SOC_I2C_FIFO_LEN (opis w i2c_engine_slave.cpp)
// Długości ramek I2C STM32 <-> ESP32 - dlaczego 32 i 31:
// - odczyt ESP32 -> STM32: zawsze całe FIFO (32 B) - ramka + zera do końca. Stała długość = jeden odczyt na jeden impuls INT, bez osobnej fazy "długość",
//   więc nie ma czego rozsynchronizować. ESP32 wykrywa odczyt po tx_fifo_cnt == 0 (rejestr 6-bitowy, mieści 32) - pełne 32 B są rozpoznawane poprawnie,
// - zapis STM32 -> ESP32: zmienna długość, max 31 B. ESP32 rozpoznaje zapis do siebie po zmianie wskaźnika rx_fifo_end_addr (rejestr 5-bitowy, 0..31) -
//   zapis dokładnie 32 B przekręca wskaźnik o pełne koło, wskaźnik się "nie zmienia" i ramka jest uznana za obcą (zgubiona),
// - jeden wspólny limit 31 B dla KAŻDEJ struktury ramki: ta sama struktura może iść w obu kierunkach (np. BT), a 1 B mniej dziś niczego nie ogranicza.
//   Każda nowa struktura i2cFrame_* MUSI mieć pod definicją static_assert(sizeof(...) <= I2C_FRAME_MAX_LEN).
#define I2C_FRAME_LEN_ESP32_TO_STM32			ESP32_SLAVE_RECEIVE_BUFFER_LEN		//stała długość odczytu ESP32 -> STM32 [B] (opis wyżej)
#define I2C_FRAME_MAX_LEN						(ESP32_SLAVE_RECEIVE_BUFFER_LEN - 1)	//max długość struktury ramki i2cFrame_* w obu kierunkach [B] (opis wyżej)
static_assert(I2C_FRAME_MAX_LEN <= UINT8_MAX, "dataSize w i2cFrame_commonHeader (uint8_t) nie pomieści długości ramki");
#define ESP32_I2C_TX_TIMEOUT_MS					500		//czas [ms], przez jaki ESP32 czeka, aż STM32 odczyta ramkę (jeden odczyt I2C_FRAME_LEN_ESP32_TO_STM32 B po impulsie INT); po tym czasie ESP32 zgłasza timeout

//DEFINICJE I STRUKTURY KOMUNIKACYJNE POMIĘDZY STM32 i ESP32
#define I2C_COMMAND_GROUP_SYSTEM			0x00
#define I2C_COMMAND_GROUP_KEYBOARD			0x01	//DONE
#define I2C_COMMAND_GROUP_NVS				0x02
#define I2C_COMMAND_GROUP_LEDS				0x03	//DONE
#define I2C_COMMAND_GROUP_STEPPER			0x04	//DONE
#define I2C_COMMAND_GROUP_BTAUDIO			0x05


//I2C_COMMAND_GROUP_SYSTEM					0x00
//#define SYSTEM_KEEPALIV					0x01
//#define SYSTEM_CRC_ERROR					0x02
//#define SYSTEM_CRC_OK						0x03
//ramki łącza STM32 <-> ESP32 (SYNC / KEEPALIVE): opis mechanizmu - comunicationLink.h (ten sam katalog), kod - klasy esp32Link (STM32) i stm32Link (ESP32)
typedef struct {
	i2cFrame_commonHeader i2cframeCommandHeader;
	struct systemStruct systemData;
} i2cFrame_system;
static_assert(sizeof(i2cFrame_system) <= I2C_FRAME_MAX_LEN, "ramka SYSTEM dłuższa niż I2C_FRAME_MAX_LEN");
#define SYSTEM_I2C_SYNC						0x01	//STM32 -> ESP32: synchronizacja ("zerowanie") łącza; linkData.senderBootId = boot ID STM32, linkData.echoBootId = ostatni znany boot ID ESP32
#define SYSTEM_I2C_SYNC_ACK					0x02	//ESP32 -> STM32: odpowiedź na SYNC; linkData.senderBootId = boot ID ESP32, linkData.echoBootId = senderBootId z SYNC
#define SYSTEM_I2C_KEEPALIVE				0x03	//STM32 -> ESP32: keep-alive (co I2C_LINK_SYNC_PERIOD_MS przy łączu UP)
#define SYSTEM_I2C_KEEPALIVE_ACK			0x04	//ESP32 -> STM32: odpowiedź na KEEPALIVE; linkData.senderBootId = boot ID ESP32, linkData.echoBootId = senderBootId z KEEPALIVE


//I2C_COMMAND_GROUP_KEYBOARD				0x01
typedef struct {
	i2cFrame_commonHeader i2cframeCommandHeader;
	union keyboardUnion keyboardData;
} i2cFrame_keyboardFrame;
static_assert(sizeof(i2cFrame_keyboardFrame) <= I2C_FRAME_MAX_LEN, "ramka klawiatury dłuższa niż I2C_FRAME_MAX_LEN");
#define HMI_INPUT_BUTTON					'b'		//oznacza, że przycisk został zwolniony (po osiagnięciu czasu long press lub przed tym czasem)
#define HMI_INPUT_BUTTON_LONG_AND_PRESSED	'B'		//oznacza, że przycisk jest nadal wciśnięty po osiagnięciu czasu long press 
#define HMI_INPUT_VOLUME					'v'		//oznacza, że poruszany jest encoder głośności
#define HMI_INPUT_EQUALISER					'e'		//oznacza, że poruszany jest encoder equalizera
#define HMI_INPUT_VIRTUAL					'N'		//"null keyboard": klawisz WIRTUALNY - wkładany do kolejki menu przez sam STM32 (np. ESP32_LINK_RESTORED_VIRTUAL_KEYBOARD), nie z klawiatury; ESP32 NIGDY nie wysyła tego kodu (zarezerwowany)
#define LONG_PRESS_BIT_MASK					0b10000000
//KLAWISZE I CZAS WSPÓLNE DLA OBU UKŁADÓW (D4: dawniej te same liczby osobno w STM32 i ESP32)
#define KBRD_VALUE_POWER_LONG				0xfe	//długi POWER puszczony: STM32 wyłącza radio, a przy łączu DOWN sam ESP32
#define KBRD_VALUE_RESET_TO_DEFAULT			0xa3	//długie BUT2 + BUT3 + BUT4 + EQ: reset fabryczny; przy łączu DOWN ESP32 kasuje swój NVS
#define POWER_OFF_GPIO_RELEASE_MS			2000	//[ms] power off: po tym czasie pin wyłączania wraca na 0 (STM32: PA0, ESP32: GP1 w MCP23008), gdy układ dalej działa z USB - inaczej Power ON nie włączy przekaźnika




//I2C_COMMAND_GROUP_NVS					0x02
//#define NVS_KEY_IS_INITIALISED			(const char[]){0x01,0x01}
#define NVS_KEY_MOTOR_BEGIN_OFFSET		(const char[]){0x01,0x02}
#define NVS_KEY_MOTOR_END_OFFSET				(const char[]){0x01,0x03}

//#define NVS_KEY_IS_INITIALISED_ANSWER   "YES"
//#define NVS_KEY_i8_test					"test"
//#define NVS_KEY_BLOB_MotorParameters	"MotorParam"




//I2C_COMMAND_GROUP_LEDS				0x03
typedef struct {
	i2cFrame_commonHeader i2cframeCommandHeader;
	struct hmiLeds ledsData;
} i2cFrame_hmiLeds;
static_assert(sizeof(i2cFrame_hmiLeds) <= I2C_FRAME_MAX_LEN, "ramka LED dłuższa niż I2C_FRAME_MAX_LEN");


//I2C_COMMAND_GROUP_STEPPER			0x04
typedef struct {
	i2cFrame_commonHeader i2cframeCommandHeader;
	struct stepperMotorStruct stepperData;
} i2cFrame_stepper;
static_assert(sizeof(i2cFrame_stepper) <= I2C_FRAME_MAX_LEN, "ramka silnika dłuższa niż I2C_FRAME_MAX_LEN");
#define MOTOR_SUBCOMMAND_CALIBRATION			0x00
#define MOTOR_SUBCOMMAND_GOTO_ABSOLUT			0x01
#define MOTOR_SUBCOMMAND_GOTO_IN_BOARDERS		0x02
#define MOTOR_SUBCOMMAND_MOVE_BY_ABSOLUT		0x03
#define MOTOR_SUBCOMMAND_MOVE_BY_BOARDER		0x04
#define MOTOR_SUBCOMMAND_PERCENTS_ABSOLUT		0x05
#define MOTOR_SUBCOMMAND_PERCENTS_BOARDER		0x06
#define MOTOR_SUBCOMMAND_POWER_OFF				0x07





//I2C_COMMAND_GROUP_BTAUDIO			0x05
typedef struct {
	i2cFrame_commonHeader i2cframeCommandHeader;
	struct btAudioStruct btAudioData;
} i2cFrame_btAudio;
static_assert(sizeof(i2cFrame_btAudio) <= I2C_FRAME_MAX_LEN, "ramka BT dłuższa niż I2C_FRAME_MAX_LEN");
//informacje o STANIE BT wysyłane przez ESP32 do STM32 (_STATE_)
#define BT_SUBCOMMAND_STATE_DEVICE_ON_OFF		0x00	//btAudioDeviceOn_Off
#define BT_SUBCOMMAND_STATE_CONNECTION			0x01	//onConnCallbackStates
#define BT_SUBCOMMAND_STATE_AVRC_PLAY_STATUS	0x02	//onAVRCPlayStatusCallbackStates
#define BT_SUBCOMMAND_STATE_I2S_PINS			0x03	//highZstateState
//#define BT_SUBCOMMAND_STATE_AUDIO				0x04	//onAudioStateCallbackStates - nieużywane
//KOMENDY BT wysyłane przez STM32 do ESP32 (_CMD_) - osobna numeracja od _STATE_ (od 0x10, żeby w logach nie myliły się z ramkami stanu)
//ESP32: wykonuje task btAudioReceivedDataParser (kolejka obiektu BT); te same komendy ESP32 zleca sobie sam (np. Off przy utracie łącza)
#define BT_SUBCOMMAND_CMD_DEVICE_ON_OFF			0x10	//btAudioDeviceOn_Off: BT_AUDIO_DEVICE_ON / BT_AUDIO_DEVICE_OFF
#define BT_SUBCOMMAND_CMD_AUDIO					0x11	//audioSinkCommand: bt_AudioCommand (Play, Stop, Pause, Next, Previous, FastForward, Rewind, PlayPauseToggle)
#define BT_SUBCOMMAND_CMD_STATE_REQUEST			0x12	//bez danych - ESP32 odsyła wszystkie ramki stanu (_STATE_), np. migawka po UP

#define BT_AUDIO_DEVICE_ON	true
#define BT_AUDIO_DEVICE_OFF	false
