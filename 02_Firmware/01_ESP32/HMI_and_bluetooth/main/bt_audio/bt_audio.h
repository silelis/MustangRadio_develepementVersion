#pragma once

#include "hwConfigFile.h"

#include "esp_mac.h"
#include "AudioTools.h"
#include "BluetoothA2DPSink.h"
#include "driver/gpio.h"


/*
SDKConfig required to set:
CONFIG_BT_ENABLED=y
CONFIG_BTDM_CTRL_MODE_BLE_ONLY=n
CONFIG_BTDM_CTRL_MODE_BR_EDR_ONLY=y
CONFIG_BTDM_CTRL_MODE_BTDM=n
CONFIG_BT_BLUEDROID_ENABLED=y
CONFIG_BT_CLASSIC_ENABLED=y
CONFIG_BT_A2DP_ENABLE=y
CONFIG_BT_SPP_ENABLED=y
CONFIG_BT_BLE_ENABLED=n
more info:
https://github.com/pschatzmann/ESP32-A2DP/wiki/Espressif-IDF-as-a-Component*/

#include  "common/comunication_calculate_checksum/comunication_calculate_checksum.h"
#include  "common/comunicationProtocol/comunicationProtocol.h"
#include  "common/comunicationStructures/comunicationStructures.h"
#include  "common/i2c_slave_master_queueClass/i2c_slave_master_queueClass.h"	//i2cQueue4DynamicData - kolejka parser I2C -> task BT

/*
typedef enum 
{
    highZenabled,
    i2sNotConfigured,
    i2sConfigured,
    highZdisabled
}i2sPinStates;*/


//Przełącznik: 1 = radio samo łączy się z ostatnim telefonem (przy On i po zerwaniu łącza - biblioteka ponawia do AUTOCONNECT_TRY_NUM = 1000 razy,
//telefon nie mógł się wtedy połączyć ręcznie); 0 = radio tylko czeka na połączenie z telefonu (decyzja użytkownika 2026-12-16)
#define BLUETOOTH_AUTO_RECONNECTION_WITH_MOBILE	0

//BluetoothA2DPSinkExt - biblioteczny BluetoothA2DPSink rozszerzony BEZ zmian w bibliotece (Components/ESP32-A2DP).
//Dodaje dostęp do chronionej set_last_connection(): end(false) przy Off czyści w NVS adres ostatniego telefonu, co wyłączało
//samoczynne łączenie po Off -> On; przed start() przywracamy adres zapamiętany w btConnectionState.peerAddress.
//Używane TYLKO przy BLUETOOTH_AUTO_RECONNECTION_WITH_MOBILE = 1 (dziś 0 - restoreLastConnection() nie jest wołane).
class BluetoothA2DPSinkExt : public BluetoothA2DPSink {
public:
    using BluetoothA2DPSink::BluetoothA2DPSink;	//te same konstruktory (m.in. BluetoothA2DPSink(AudioStream&))
    void restoreLastConnection(esp_bd_addr_t bda){ this->set_last_connection(bda); }
};

/*===================================================================================================================
 * KLASA bt_audio_sink - Bluetooth audio (odbiornik A2DP) w ESP32, sterowany przez STM32 po I2C
 *===================================================================================================================
 * CO ROBI
 *  Radio odtwarza muzykę z telefonu przez Bluetooth: telefon wysyła dźwięk (A2DP), ESP32 podaje go na wspólną
 *  szynę I2S do przetwornika DAC, a przyciskami radia (BUT2/3/4) sterujemy odtwarzaczem w telefonie (AVRC).
 *  Klasa opakowuje bibliotekę ESP32-A2DP (BluetoothA2DPSink) i dodaje to, czego radio wymaga:
 *   - BT działa TYLKO na polecenie STM32 (On / Off) - STM32 decyduje, które źródło audio gra;
 *   - ochrona wspólnej szyny I2S (patrz "HIGH-Z" niżej);
 *   - raportowanie stanu do STM32 (ramki I2C grupy I2C_COMMAND_GROUP_BTAUDIO);
 *   - komendy odtwarzacza (play, pause, następny, ...) i przełącznik play / pause dla BUT3.
 *
 * JEDEN OBIEKT
 *  Obiekt statyczny w taskFunctionsStaticHandlersInit() (tasksFunctions.cpp), wskaźnik pBtAudio. Callbacki biblioteki
 *  nie mają parametru kontekstu - dlatego statyczny wskaźnik instance (ustawiany w konstruktorze) i metody statyczne.
 *  Obiekty biblioteki (I2SStream, BluetoothA2DPSinkExt) tworzone RAZ, przy pierwszym On, i nigdy nie usuwane przy Off
 *  (biblioteka trzyma globalne wskaźniki na siebie, których używa stos BT) - kolejne On / Off to tylko start() / end(false).
 *
 * KTO WOŁA (wątki)
 *  - task "BT audio" (btAudioReceivedDataParser, tasksFunctionsBtAudio.cpp): wykonuje WSZYSTKIE komendy - On / Off,
 *    komendy audio, żądanie stanu. Ramki dostaje z kolejki obiektu (QueueReceiveFormI2cParsingTask).
 *    On / Off trwają długo (setki ms) - dlatego nie w tasku parsera I2C;
 *  - parser I2C: tylko wkłada ramki BT ze STM32 do kolejki (QueueSendDataToBtAudioQueue, bez czekania);
 *  - utrata łącza ze STM32 / lokalny power off: QueueSendDeviceOffRequest() - "fałszywa" komenda Off do tej samej kolejki;
 *  - callbacki biblioteki (task stosu BT): tylko zapis do btConnectionState i wysyłka stanu do STM32 - nic blokującego.
 *
 * WŁĄCZANIE I WYŁĄCZANIE
 *  - Po starcie: BT wyłączony, piny I2S w high-Z, radio niewidoczne dla telefonu; STM32 dostaje stan OFF.
 *  - btAudioDeviceOn(): high-Z off -> konfiguracja I2S -> start() (radio widoczne, czeka na telefon) -> stan ON + migawka
 *    wszystkich stanów do STM32 (STM32 po resecie / zgubionej ramce ma aktualny obraz).
 *  - btAudioDeviceOff(): end(false) (rozłączenie telefonu, zatrzymanie A2DP / AVRC i I2S) -> radio niewidoczne ->
 *    zerowanie danych sesji -> high-Z pinów I2S -> stan OFF do STM32. STM32 przełącza DAC na inne źródło dopiero
 *    po potwierdzeniu high-Z (radioMenuAudioBluetooth_DestroyInit czeka max 3 s).
 *  - Radio NIE łączy się samo z ostatnim telefonem - tylko czeka, aż telefon się połączy
 *    (BLUETOOTH_AUTO_RECONNECTION_WITH_MOBILE = 0; dlaczego - opis przy przełączniku wyżej).
 *
 * HIGH-Z (wspólna szyna I2S -> DAC)
 *  Na szynę I2S nadaje też inne źródło - dwa nadajniki naraz to uszkodzenie układów. Dlatego piny I2S ESP32 są
 *  w high-Z (wejścia bez podciągania) zawsze, gdy BT nie gra: od pierwszej linii app_main, w konstruktorze, przy Off,
 *  przy utracie łącza ze STM32 i przy power off. Jedyne miejsce zmiany stanu pinów: setI2sPinsState() (stan + wysyłka
 *  do STM32). Uwaga: przy włączonym BT biblioteka sama konfiguruje I2S przy starcie strumienia - samo high-Z chroni
 *  szynę tylko przy BT wyłączonym (dlatego przy utracie łącza zawsze także Off).
 *
 * STAN I RAPORTOWANIE DO STM32
 *  btConnectionState - cały znany stan BT (włączony, połączenie, odtwarzanie, piny I2S, dane telefonu i utworu).
 *  Do STM32 idą 4 stany (sendToMaster...): DEVICE_ON_OFF, CONNECTION, AVRC_PLAY_STATUS, I2S_PINS - przy każdej zmianie
 *  i na żądanie STM32 (BT_SUBCOMMAND_CMD_STATE_REQUEST). Pozostałe pola (nazwa telefonu, tytuł, głośność, pozycja)
 *  są tylko w ESP32 - na przyszłość. Przy łączu DOWN ramka stanu jest pomijana (log), stan zostaje w strukturze.
 *
 * PRZEŁĄCZNIK PLAY / PAUSE (BUT3)
 *  AVRC nie ma komendy "przełącz" - radio musi wiedzieć, czy telefon gra. Stan zgłaszany przez telefon jest niewiarygodny
 *  (po pauzie telefon wysyła fałszywe PLAYING), więc ESP32 pamięta własny stan (playPauseTogglePlaying) i synchronizuje
 *  go z telefonem (opis przy polu). Znany błąd: KONTEKST_ZNANE_BUGI.md, BT-1.
 *
 * ZASADY
 *  - Bez zmian w bibliotece (Components/ESP32-A2DP) - rozszerzenia przez klasę pochodną BluetoothA2DPSinkExt.
 *  - Ramki do STM32: wyzerowane (= {}), nagłówek przez seti2cFrame_btAudioHeaderData(), pData z new (std::nothrow).
 *  - Po zmianie wersji IDF / biblioteki sprawdzić na sprzęcie wszystkie przypadki high-Z.
 *===================================================================================================================*/
class bt_audio_sink{
public:
    //tworzenie / niszczenie; high-Z pinów I2S (statyczna - wołana też przed utworzeniem obiektu, na początku app_main)
    bt_audio_sink(int pin_bck, int pin_ws, int pin_data);
    ~bt_audio_sink(void);
    static esp_err_t i2sHighImpedanceEnabled(int pin_bck, int pin_ws, int pin_data);

public:
    //On / Off - tylko z taska BT (długie operacje)
    void btAudioDeviceOn(void);
    void btAudioDeviceOff(void);
    //wysyłka danych z btConnectionState do STM32 - wołane z callbacków, docelowo także na żądanie STM32
    void sendToMasterDeviceOnOffState(void);		//BT_SUBCOMMAND_STATE_DEVICE_ON_OFF z btConnectionState.btAudioDeviceOn_Off
    void sendToMasterConnectionState(void);		//BT_SUBCOMMAND_STATE_CONNECTION z btConnectionState.onConnCallbackStates
    void sendToMasterAVRCPlayStatus(void);		//BT_SUBCOMMAND_STATE_AVRC_PLAY_STATUS z btConnectionState.onAVRCPlayStatusCallbackStates
    void sendToMasterI2sPinsState(void);		//BT_SUBCOMMAND_STATE_I2S_PINS z btConnectionState.highZstateState

	//komendy odtwarzacza do telefonu (AVRC) - task BT; BT wyłączony = nic
	void btAudioPlay(void);
	void btAudioStop(void);
	void btAudioPause(void);
	void btAudioPlayPauseToggle(void);	//przełącznik play / pause (BUT3) wg własnego stanu playPauseTogglePlaying (nie wg stanu AVRC z telefonu)
	void btAudioNext(void);
	void btAudioPrevious(void);
	void btAudioFastForward(void);
	void btAudioRewind(void);

    //kolejka ramek BT od STM32: parser I2C -> task btAudioReceivedDataParser (On/Off i komendy A2DP trwają długo - nie w tasku parsera)
    BaseType_t QueueSendDataToBtAudioQueue(i2cFrame_transmitQueue *pvItemToQueue);	//parser I2C, bez czekania; pdFALSE - pData już zwolniony przez QueueSend (i2cQueue4DynamicData)
    BaseType_t QueueReceiveFormI2cParsingTask(i2cFrame_transmitQueue *pvBuffer, TickType_t xTicksToWait);	//task BT
    void QueueDeleteDataFormI2cParsingTask(i2cFrame_transmitQueue structWithPointer);	//task BT - zwalnia pData po skopiowaniu ramki
    BaseType_t QueueSendDeviceOffRequest(void);	//zlecenie BT Off do taska BT (utrata łącza, power off) - ta sama ramka co komenda STM32; high-Z robi wywołujący od razu

private:
    static i2sPinStates i2sState;	//i2sPinStates - wspólny enum z comunicationStructures.h (wysyłany do STM32)
    static bt_audio_sink* instance;	//jedyny obiekt klasy - dla callbacków biblioteki bez parametru kontekstu (void* obj); ustawiany w konstruktorze
    //pomocnicze do wysyłki ramek BT do STM32 - statyczne, bo wołane także z callbacków
    static void seti2cFrame_btAudioHeaderData(i2cFrame_btAudio* btAudioFrame);
    static BaseType_t PrepareBtDataAndSent_to_i2cQueueSend(i2cFrame_btAudio* dataToSend);
    //callbacki biblioteki ESP32-A2DP - metody statyczne, aby miały dostęp do prywatnego btConnectionState przez instance
    static void onConnCallback(esp_a2d_connection_state_t state, void*);
    static void onAVRCPlayStatusCallback(esp_avrc_playback_stat_t playback);
    static void onAudioStateCallback(esp_a2d_audio_state_t state, void*);	//-> btConnectionState.audioState
    static void onAvrcConnectionStateCallback(bool connected);				//-> btConnectionState.avrcConnected
    static void onVolumeChangeCallback(int volume);							//-> btConnectionState.volume (0-127)
    static void onSampleRateCallback(uint16_t rate);						//-> btConnectionState.sampleRate
    static void onPlayPosCallback(uint32_t play_pos);						//-> btConnectionState.playPosMs
    static void onMetadataCallback(uint8_t id, const uint8_t* text);		//-> btConnectionState.title / artist / album
    //static void sendToMasterI2sPinsState(i2sPinStates i2s_pins_state);
    int pin_bck;
    int pin_ws;
    int pin_data;
    bool playPauseTogglePlaying = false;	//stan przełącznika BUT3: true = ostatnio play (gra), false = pause; zmienia btAudioPlayPauseToggle(); synchronizacja z telefonem:
											//false - AVRC PAUSED / STOPPED (od razu), strumień SUSPEND, rozłączenie; true - TYLKO strumień STARTED (AVRC PLAYING fałszywe ~0,7 s po pauzie;
											//strumień po pauzie płynie jeszcze 2-4 s - test 2026-12-16)
    I2SStream *i2s = nullptr;
    BluetoothA2DPSinkExt *a2dp_sink = nullptr;
    i2cQueue4DynamicData *ParserDataToBtAudioQueue = nullptr;	//tworzona w konstruktorze

    
    esp_err_t i2sHighImpedanceDisable(void);
    void setI2sPinsState(i2sPinStates newState);	//jedyne miejsce zmiany stanu pinów: i2sState + btConnectionState.highZstateState + wysyłka do STM32
    void refreshPeerName(void);	//kopiuje nazwę telefonu z biblioteki do btConnectionState.peerName (nazwa przychodzi asynchronicznie po CONNECTED)
	struct{
				bool btAudioDeviceOn_Off = false;
				bt_AudioCommand audioSinkCommand = Play;													//0
				i2sPinStates highZstateState = highZenabled;												//0, ustawiane przez setI2sPinsState() - wszystkie 4 stany
				bt_onConnCallbackStats onConnCallbackStates = BT_ESP_A2D_CONNECTION_STATE_DISCONNECTED;	//0
		//		bt_onAudioStateCallbackStates onAudioStateCallbackStates;
				bt_onAVRCPlayStatusCallback onAVRCPlayStatusCallbackStates = BT_ESP_AVRC_PLAYBACK_STOPPED;	//0
				//A2DP
				esp_a2d_audio_state_t audioState = ESP_A2D_AUDIO_STATE_SUSPEND;		//0, set_on_audio_state_changed
				uint16_t sampleRate = 0;												//[Hz] set_sample_rate_callback
				//urządzenie zdalne (telefon) - uzupełniane przy ESP_A2D_CONNECTION_STATE_CONNECTED
				char peerName[ESP_BT_GAP_MAX_BDNAME_LEN + 1] = {};					//get_peer_name()
				esp_bd_addr_t peerAddress = {};										//get_current_peer_address() (MAC, 6 bajtów)
				//AVRC
				bool avrcConnected = false;											//set_avrc_connection_state_callback
				int volume = 0;														//0-127, set_avrc_rn_volumechange
				uint32_t playPosMs = 0;												//[ms] set_avrc_rn_play_pos_callback
				char title[64] = {};													//set_avrc_metadata_callback (ESP_AVRC_MD_ATTR_TITLE), obcinane do 63 znaków
				char artist[64] = {};												//set_avrc_metadata_callback (ESP_AVRC_MD_ATTR_ARTIST)
				char album[64] = {};													//set_avrc_metadata_callback (ESP_AVRC_MD_ATTR_ALBUM)
	}btConnectionState;

//public: // ale potem ma być private


};