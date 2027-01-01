#include "bt_audio.h"
#include "i2c_engine/i2c_engine_slave.h"
#include <new>	// std::nothrow
#include "common/myPrintfTask/myPrintfTask.h"	// logi przez task printujący (pPrintf->feedPrintf) - klasa wspólna z STM32

bt_audio_sink* bt_audio_sink::instance = nullptr;

/********************************************************************
 * @brief  Uzupełnia nagłówek ramki BT do STM32: grupa, długość, CRC
 *
 * Wołać PO wpisaniu danych (podkomenda + wartość) - CRC liczone z całej
 * ramki. Ramka musi być wcześniej wyzerowana (= {}), żeby w CRC i w
 * danych dla STM32 nie było przypadkowych bajtów.
 *
 * @param  [btAudioFrame] [i2cFrame_btAudio*] ramka do uzupełnienia
 *
 * @return NONE
 *******************************************************************/
void bt_audio_sink::seti2cFrame_btAudioHeaderData(i2cFrame_btAudio* btAudioFrame){
    btAudioFrame->i2cframeCommandHeader.commandGroup=I2C_COMMAND_GROUP_BTAUDIO;
    btAudioFrame->i2cframeCommandHeader.dataSize=sizeof(i2cFrame_btAudio);
    btAudioFrame->i2cframeCommandHeader.crcSum=calculate_checksum(btAudioFrame, btAudioFrame->i2cframeCommandHeader.dataSize);
}

/********************************************************************
 * @brief  Wkłada gotową ramkę BT do kolejki nadawczej I2C (do STM32)
 *
 * Kopiuje ramkę do nowego bufora (pData, new (std::nothrow)) i oddaje
 * go kolejce slave I2C (p_i2cSlave). Ramkę odczyta STM32 przy
 * najbliższym odpytaniu ESP32.
 *
 * @param  [dataToSend] [i2cFrame_btAudio*] ramka z nagłówkiem
 * 			(seti2cFrame_btAudioHeaderData)
 *
 * @return [BaseType_t] pdTRUE - ramka w kolejce; pdFALSE - łącze ze
 * 			STM32 DOWN lub pełna kolejka (pData zwolniony przez kolejkę)
 *
 * @note   Statyczna - wołana także z callbacków biblioteki.
 *******************************************************************/
BaseType_t bt_audio_sink::PrepareBtDataAndSent_to_i2cQueueSend(i2cFrame_btAudio* dataToSend){
    extern i2cEngin_slave *p_i2cSlave;

    i2cFrame_transmitQueue dataToTransmitQueue;
    dataToTransmitQueue.pData = new (std::nothrow) char[dataToSend->i2cframeCommandHeader.dataSize];	// nothrow: przy braku pamięci nullptr
    if (dataToTransmitQueue.pData != NULL){	//C6 (brak RAM restartował ESP32): bez assert - ramka pominięta, stan zostaje w btConnectionState
        memcpy(dataToTransmitQueue.pData,dataToSend, dataToSend->i2cframeCommandHeader.dataSize);
        dataToTransmitQueue.dataSize = dataToSend->i2cframeCommandHeader.dataSize;
        return p_i2cSlave->i2cSendDataToTransisionQueue(&dataToTransmitQueue);
    }
    else{
        return pdFALSE;
    }
}

/*
void bt_audio_sink::sendToMasterI2sPinsState(i2sPinStates i2s_pins_state){
    bt_audio_sink::i2sState=i2s_pins_state;
    i2cFrame_btAudio temp_btAudioFrame;
    temp_btAudioFrame.btAudioData.btAudioSubcommand=BT_SUBCOMMAND_STATE_I2S_PINS;
    temp_btAudioFrame.btAudioData.btAudioUnion.highZstateState = i2s_pins_state;
    seti2cFrame_btAudioHeaderData(&temp_btAudioFrame);
    assert(PrepareBtDataAndSent_to_i2cQueueSend(&temp_btAudioFrame));
}
*/

/********************************************************************
 * @brief  Wysyła do STM32 stan "BT włączony / wyłączony"
 *
 * Ramka BT_SUBCOMMAND_STATE_DEVICE_ON_OFF z
 * btConnectionState.btAudioDeviceOn_Off. Wołana na końcu On i Off oraz
 * na żądanie STM32 (migawka stanu).
 *
 * @return NONE
 *
 * @note   Ramka niewysłana (łącze DOWN / pełna kolejka) - tylko log;
 * 			stan zostaje w strukturze i pójdzie w następnej migawce.
 *******************************************************************/
void bt_audio_sink::sendToMasterDeviceOnOffState(void){
    i2cFrame_btAudio temp_btAudioFrame = {};	//jak w sendToMasterConnectionState()
    temp_btAudioFrame.btAudioData.btAudioSubcommand=BT_SUBCOMMAND_STATE_DEVICE_ON_OFF;
    temp_btAudioFrame.btAudioData.btAudioUnion.btAudioDeviceOn_Off = this->btConnectionState.btAudioDeviceOn_Off;
    seti2cFrame_btAudioHeaderData(&temp_btAudioFrame);
    BaseType_t frameQueued = PrepareBtDataAndSent_to_i2cQueueSend(&temp_btAudioFrame);
    if (frameQueued != pdTRUE){	// łącze DOWN (bramka) / pełna kolejka TX - ramka stanu pominięta (pData już zwolniony), stan zostaje w btConnectionState; dawniej assert
        pPrintf->feedPrintf("BT audio: DEVICE_ON_OFF state frame not sent");
    }
}

/********************************************************************
 * @brief  Wysyła do STM32 stan połączenia z telefonem
 *
 * Ramka BT_SUBCOMMAND_STATE_CONNECTION z
 * btConnectionState.onConnCallbackStates (rozłączony / łączenie /
 * połączony / rozłączanie). Na tej podstawie STM32 ustawia led3.
 *
 * @return NONE
 *
 * @note   Jak sendToMasterDeviceOnOffState() - przy błędzie tylko log.
 *******************************************************************/
void bt_audio_sink::sendToMasterConnectionState(void){
    i2cFrame_btAudio temp_btAudioFrame = {};	//= {}: wyzerowana ramka - brak przypadkowych bajtów (padding, reszta unii) w CRC i w danych dla STM32
    temp_btAudioFrame.btAudioData.btAudioSubcommand=BT_SUBCOMMAND_STATE_CONNECTION;
    temp_btAudioFrame.btAudioData.btAudioUnion.onConnCallbackStates = this->btConnectionState.onConnCallbackStates;
    seti2cFrame_btAudioHeaderData(&temp_btAudioFrame);
    BaseType_t frameQueued = PrepareBtDataAndSent_to_i2cQueueSend(&temp_btAudioFrame);
    if (frameQueued != pdTRUE){	// łącze DOWN (bramka) / pełna kolejka TX - ramka stanu pominięta (pData już zwolniony), stan zostaje w btConnectionState; dawniej assert
        pPrintf->feedPrintf("BT audio: CONNECTION state frame not sent");
    }
}

/********************************************************************
 * @brief  Wysyła do STM32 stan odtwarzacza w telefonie (AVRC)
 *
 * Ramka BT_SUBCOMMAND_STATE_AVRC_PLAY_STATUS z
 * btConnectionState.onAVRCPlayStatusCallbackStates (stop / gra /
 * pauza / przewijanie / błąd) - tak, jak zgłasza telefon.
 *
 * @return NONE
 *
 * @note   Stan z telefonu bywa fałszywy (PLAYING po pauzie) - do
 * 			informacji, NIE do decyzji play / pause (patrz
 * 			btAudioPlayPauseToggle). Przy błędzie wysyłki tylko log.
 *******************************************************************/
void bt_audio_sink::sendToMasterAVRCPlayStatus(void){
    i2cFrame_btAudio temp_btAudioFrame = {};	//jak wyżej
    temp_btAudioFrame.btAudioData.btAudioSubcommand=BT_SUBCOMMAND_STATE_AVRC_PLAY_STATUS;
    temp_btAudioFrame.btAudioData.btAudioUnion.onAVRCPlayStatusCallbackStates = this->btConnectionState.onAVRCPlayStatusCallbackStates;
    seti2cFrame_btAudioHeaderData(&temp_btAudioFrame);
    BaseType_t frameQueued = PrepareBtDataAndSent_to_i2cQueueSend(&temp_btAudioFrame);
    if (frameQueued != pdTRUE){	// łącze DOWN (bramka) / pełna kolejka TX - ramka stanu pominięta (pData już zwolniony), stan zostaje w btConnectionState; dawniej assert
        pPrintf->feedPrintf("BT audio: AVRC_PLAY_STATUS state frame not sent");
    }
}

/********************************************************************
 * @brief  Wysyła do STM32 stan pinów I2S ESP32
 *
 * Ramka BT_SUBCOMMAND_STATE_I2S_PINS z
 * btConnectionState.highZstateState. STM32 przełącza DAC na inne
 * źródło dopiero po otrzymaniu highZenabled (szyna wolna).
 *
 * @return NONE
 *
 * @note   Wołana przez setI2sPinsState() przy każdej zmianie stanu
 * 			pinów oraz w migawce stanu. Przy błędzie wysyłki tylko log.
 *******************************************************************/
void bt_audio_sink::sendToMasterI2sPinsState(void){
    i2cFrame_btAudio temp_btAudioFrame = {};	//jak w sendToMasterConnectionState()
    temp_btAudioFrame.btAudioData.btAudioSubcommand=BT_SUBCOMMAND_STATE_I2S_PINS;
    temp_btAudioFrame.btAudioData.btAudioUnion.highZstateState = this->btConnectionState.highZstateState;
    seti2cFrame_btAudioHeaderData(&temp_btAudioFrame);
    BaseType_t frameQueued = PrepareBtDataAndSent_to_i2cQueueSend(&temp_btAudioFrame);
    if (frameQueued != pdTRUE){	// łącze DOWN (bramka) / pełna kolejka TX - ramka stanu pominięta (pData już zwolniony), stan zostaje w btConnectionState; dawniej assert
        pPrintf->feedPrintf("BT audio: I2S_PINS state frame not sent");
    }
}

/********************************************************************
 * @brief  Jedyne miejsce zmiany stanu pinów I2S (zapis + raport do STM32)
 *
 * Zapisuje nowy stan w btConnectionState.highZstateState
 * i od razu wysyła go do STM32. Sama NIE konfiguruje pinów - robią to
 * i2sHighImpedanceEnabled() / i2sHighImpedanceDisable() / i2s->begin(),
 * które potem wołają tę funkcję.
 *
 * @param  [newState] [i2sPinStates] highZenabled / i2sNotConfigured /
 * 			i2sConfigured / highZdisabled
 *
 * @return NONE
 *******************************************************************/
void bt_audio_sink::setI2sPinsState(i2sPinStates newState){
    this->btConnectionState.highZstateState = newState;
    this->sendToMasterI2sPinsState();
}



/********************************************************************
 * @brief  Callback biblioteki: zmiana połączenia z telefonem (A2DP)
 *
 * Zapisuje stan w btConnectionState.onConnCallbackStates i wysyła go do
 * STM32 (led3). Przy połączeniu zapamiętuje adres i nazwę telefonu.
 * Przy rozłączeniu zeruje przełącznik play / pause (po ponownym
 * połączeniu pierwsze BUT3 = play).
 *
 * @param  [state] [esp_a2d_connection_state_t] nowy stan połączenia
 *
 * @return NONE
 *
 * @note   Kontekst: task stosu BT - tylko zapis i wysyłka, nic
 * 			blokującego. Bez obiektu (instance == nullptr) - nic.
 *******************************************************************/
void bt_audio_sink::onConnCallback(esp_a2d_connection_state_t state, void*){
    if (bt_audio_sink::instance == nullptr){	//guard: callback bez obiektu klasy (przed konstruktorem / po destruktorze)
        return;
    }
    bt_audio_sink* self = bt_audio_sink::instance;
    switch(state){
        case ESP_A2D_CONNECTION_STATE_DISCONNECTED:     /*!< connection released  */
            pPrintf->feedPrintf("onConnCallback: ESP_A2D_CONNECTION_STATE_DISCONNECTED");
            self->btConnectionState.onConnCallbackStates = BT_ESP_A2D_CONNECTION_STATE_DISCONNECTED;
            self->playPauseTogglePlaying = false;	//telefon rozłączony - strumienia nie ma (SUSPEND może nie przyjść); po połączeniu pierwsze BUT3 = play, chyba że telefon sam zacznie grać (STARTED)
            break;
        case ESP_A2D_CONNECTION_STATE_CONNECTING:       /*!< connecting remote device */
            pPrintf->feedPrintf("onConnCallback: ESP_A2D_CONNECTION_STATE_CONNECTING");
            self->btConnectionState.onConnCallbackStates = BT_ESP_A2D_CONNECTION_STATE_CONNECTING;
            break;
        case ESP_A2D_CONNECTION_STATE_CONNECTED:        /*!< connection established */
            pPrintf->feedPrintf("onConnCallback: ESP_A2D_CONNECTION_STATE_CONNECTED");
            self->btConnectionState.onConnCallbackStates = BT_ESP_A2D_CONNECTION_STATE_CONNECTED;
            memcpy(self->btConnectionState.peerAddress, *self->a2dp_sink->get_current_peer_address(), ESP_BD_ADDR_LEN);	//adres ustawiony przez bibliotekę przed wywołaniem callbacku
            self->refreshPeerName();	//nazwa może tu być jeszcze pusta/nieaktualna - dociągana w kolejnych callbackach
            break;
        case ESP_A2D_CONNECTION_STATE_DISCONNECTING:    /*!< disconnecting remote device */
            pPrintf->feedPrintf("onConnCallback: ESP_A2D_CONNECTION_STATE_DISCONNECTING");
            self->btConnectionState.onConnCallbackStates = BT_ESP_A2D_CONNECTION_STATE_DISCONNECTING;
            break;
    }
    self->sendToMasterConnectionState();
}

/*
static void onAudioStateCallback(esp_a2d_audio_state_t state, void*){
    
    i2cFrame_btAudio temp_btAudioFrame;
    switch(state){
            case ESP_A2D_AUDIO_STATE_SUSPEND:           //!< audio stream datapath suspended by remote device
                pPrintf->feedPrintf("onAudioStateCallback ESP_A2D_AUDIO_STATE_SUSPEND");
                break;
            case ESP_A2D_AUDIO_STATE_STARTED:           //< audio stream datapath started 
                pPrintf->feedPrintf("onAudioStateCallback ESP_A2D_AUDIO_STATE_STARTED");
                break;
   
            //case ESP_A2D_AUDIO_STATE_STOPPED: //aka ESP_A2D_AUDIO_STATE_SUSPEND            //!< @note Deprecated 
            //case ESP_A2D_AUDIO_STATE_REMOTE_SUSPEND: //aka ESP_A2D_AUDIO_STATE_SUSPEND     //!< @note Deprecated 
    }

    seti2cFrame_btAudioHeaderData(&temp_btAudioFrame);
    extern i2cEngin_slave *p_i2cSlave;

}*/

/********************************************************************
 * @brief  Callback biblioteki: telefon zgłasza stan odtwarzacza (AVRC)
 *
 * Zapisuje stan w btConnectionState.onAVRCPlayStatusCallbackStates
 * i wysyła go do STM32. Synchronizacja przełącznika BUT3: PAUSED /
 * STOPPED -> "pauza" (telefon zgłasza je od razu i wiarygodnie);
 * PLAYING celowo NIE zmienia przełącznika - telefon wysyła fałszywe
 * PLAYING 0,6-0,9 s po każdej pauzie.
 *
 * @param  [playback] [esp_avrc_playback_stat_t] stan odtwarzacza
 *
 * @return NONE
 *
 * @note   Przy okazji dociąga nazwę telefonu (przy CONNECTED mogła
 * 			jeszcze nie dotrzeć). Kontekst: task stosu BT.
 *******************************************************************/
void bt_audio_sink::onAVRCPlayStatusCallback(esp_avrc_playback_stat_t playback){
    if (bt_audio_sink::instance == nullptr){	//guard: jak w onConnCallback
        return;
    }
    bt_audio_sink* self = bt_audio_sink::instance;
    switch(playback){
        case  ESP_AVRC_PLAYBACK_STOPPED:               /*!< stopped */
            pPrintf->feedPrintf("onAVRCPlayStatusCallback: ESP_AVRC_PLAYBACK_STOPPED");
            self->btConnectionState.onAVRCPlayStatusCallbackStates = BT_ESP_AVRC_PLAYBACK_STOPPED;
            self->playPauseTogglePlaying = false;	//przełącznik BUT3: stop / pauza zgłoszone od razu (także z telefonu); PLAYING z telefonu NIE ustawia (fałszywe po pauzie) - true tylko strumień STARTED
            break;
        case ESP_AVRC_PLAYBACK_PLAYING:                /*!< playing */
            pPrintf->feedPrintf("onAVRCPlayStatusCallback: ESP_AVRC_PLAYBACK_PLAYING");
            self->btConnectionState.onAVRCPlayStatusCallbackStates = BT_ESP_AVRC_PLAYBACK_PLAYING;
            break;
        case ESP_AVRC_PLAYBACK_PAUSED:                 /*!< paused */
            pPrintf->feedPrintf("onAVRCPlayStatusCallback: ESP_AVRC_PLAYBACK_PAUSED");
            self->btConnectionState.onAVRCPlayStatusCallbackStates = BT_ESP_AVRC_PLAYBACK_PAUSED;
            self->playPauseTogglePlaying = false;	//jak wyżej
            break;
        case ESP_AVRC_PLAYBACK_FWD_SEEK:               /*!< forward seek */
            pPrintf->feedPrintf("onAVRCPlayStatusCallback: ESP_AVRC_PLAYBACK_FWD_SEEK");
            self->btConnectionState.onAVRCPlayStatusCallbackStates = BT_ESP_AVRC_PLAYBACK_FWD_SEEK;
            break;
        case ESP_AVRC_PLAYBACK_REV_SEEK:               /*!< reverse seek */
            pPrintf->feedPrintf("onAVRCPlayStatusCallback: ESP_AVRC_PLAYBACK_REV_SEEK");
            self->btConnectionState.onAVRCPlayStatusCallbackStates = BT_ESP_AVRC_PLAYBACK_REV_SEEK;
            break;
        case ESP_AVRC_PLAYBACK_ERROR:                  /*!< error */
            pPrintf->feedPrintf("onAVRCPlayStatusCallback: ESP_AVRC_PLAYBACK_ERROR");
            self->btConnectionState.onAVRCPlayStatusCallbackStates = BT_ESP_AVRC_PLAYBACK_ERROR;
            break;
    }
    self->refreshPeerName();	//dociąga nazwę telefonu, która przy CONNECTED mogła jeszcze nie dotrzeć
    self->sendToMasterAVRCPlayStatus();
}

/********************************************************************
 * @brief  Callback biblioteki: strumień audio z telefonu ruszył / stanął
 *
 * STARTED - dźwięk faktycznie płynie do radia; SUSPEND - telefon
 * zatrzymał strumień (po pauzie dopiero po 2-4 s). Ustawia przełącznik
 * BUT3 zgodnie ze stanem - jedyne wiarygodne źródło "gra" (np. play
 * naciśnięte na telefonie).
 *
 * @param  [state] [esp_a2d_audio_state_t] STARTED / SUSPEND
 *
 * @return NONE
 *
 * @note   Log "A2DP stream ..." - diagnostyka BT-1
 * 			(KONTEKST_ZNANE_BUGI.md). Kontekst: task stosu BT.
 *******************************************************************/
void bt_audio_sink::onAudioStateCallback(esp_a2d_audio_state_t state, void*){
    if (bt_audio_sink::instance == nullptr){	//guard: jak w onConnCallback
        return;
    }
    bt_audio_sink::instance->btConnectionState.audioState = state;
    bt_audio_sink::instance->playPauseTogglePlaying = (state == ESP_A2D_AUDIO_STATE_STARTED);	//play / pause zrobione na telefonie (lub opóźniony SUSPEND po naszej pauzie) - przełącznik zgodny ze stanem
    pPrintf->feedPrintf("BT audio: A2DP stream %s", (state == ESP_A2D_AUDIO_STATE_STARTED) ? "STARTED" : "SUSPEND");	//kiedy telefon faktycznie zatrzymuje / wznawia strumień (play/pause, BUT3)
}

/********************************************************************
 * @brief  Callback biblioteki: kanał sterowania AVRC połączony / rozłączony
 *
 * AVRC (komendy odtwarzacza, stan, metadane) łączy się po A2DP. Zapis
 * w btConnectionState.avrcConnected i odświeżenie nazwy telefonu.
 *
 * @param  [connected] [bool] true - AVRC połączone
 *
 * @return NONE
 *******************************************************************/
void bt_audio_sink::onAvrcConnectionStateCallback(bool connected){
    if (bt_audio_sink::instance == nullptr){	//guard: jak wyżej
        return;
    }
    bt_audio_sink::instance->btConnectionState.avrcConnected = connected;
    bt_audio_sink::instance->refreshPeerName();	//AVRC łączy się po A2DP - nazwa telefonu zwykle już dotarła
}

/********************************************************************
 * @brief  Callback biblioteki: telefon zmienił głośność (0-127)
 *
 * Tylko zapis w btConnectionState.volume (do STM32 nie wysyłane -
 * na przyszłość).
 *
 * @param  [volume] [int] głośność 0-127
 *
 * @return NONE
 *******************************************************************/
void bt_audio_sink::onVolumeChangeCallback(int volume){
    if (bt_audio_sink::instance == nullptr){	//guard: jak wyżej
        return;
    }
    bt_audio_sink::instance->btConnectionState.volume = volume;
}

/********************************************************************
 * @brief  Callback biblioteki: częstotliwość próbkowania strumienia [Hz]
 *
 * Tylko zapis w btConnectionState.sampleRate (na przyszłość).
 *
 * @param  [rate] [uint16_t] np. 44100 / 48000
 *
 * @return NONE
 *******************************************************************/
void bt_audio_sink::onSampleRateCallback(uint16_t rate){
    if (bt_audio_sink::instance == nullptr){	//guard: jak wyżej
        return;
    }
    bt_audio_sink::instance->btConnectionState.sampleRate = rate;
}

/********************************************************************
 * @brief  Callback biblioteki: pozycja w utworze [ms] (co 1 s)
 *
 * Tylko zapis w btConnectionState.playPosMs (na przyszłość; możliwe
 * źródło sygnału "gra" dla BT-1 - KONTEKST_ZNANE_BUGI.md).
 *
 * @param  [play_pos] [uint32_t] pozycja w ms
 *
 * @return NONE
 *******************************************************************/
void bt_audio_sink::onPlayPosCallback(uint32_t play_pos){
    if (bt_audio_sink::instance == nullptr){	//guard: jak wyżej
        return;
    }
    bt_audio_sink::instance->btConnectionState.playPosMs = play_pos;
}

/********************************************************************
 * @brief  Callback biblioteki: metadane utworu (tytuł, wykonawca, album)
 *
 * Kopiuje tekst do btConnectionState.title / artist / album (obcinane
 * do 63 znaków, zawsze z zakończeniem '\0'). Pozostałe atrybuty
 * (numer utworu, gatunek, ...) są pomijane.
 *
 * @param  [id] [uint8_t] ESP_AVRC_MD_ATTR_TITLE / _ARTIST / _ALBUM / ...
 * @param  [text] [const uint8_t*] tekst UTF-8 (nullptr - pomijany)
 *
 * @return NONE
 *******************************************************************/
void bt_audio_sink::onMetadataCallback(uint8_t id, const uint8_t* text){
    if ((bt_audio_sink::instance == nullptr) || (text == nullptr)){	//guard: jak wyżej + brak tekstu
        return;
    }
    char* target = nullptr;
    size_t targetSize = 0;
    switch(id){
        case ESP_AVRC_MD_ATTR_TITLE:
            target = bt_audio_sink::instance->btConnectionState.title;
            targetSize = sizeof(bt_audio_sink::instance->btConnectionState.title);
            break;
        case ESP_AVRC_MD_ATTR_ARTIST:
            target = bt_audio_sink::instance->btConnectionState.artist;
            targetSize = sizeof(bt_audio_sink::instance->btConnectionState.artist);
            break;
        case ESP_AVRC_MD_ATTR_ALBUM:
            target = bt_audio_sink::instance->btConnectionState.album;
            targetSize = sizeof(bt_audio_sink::instance->btConnectionState.album);
            break;
        default:	//pozostałe atrybuty (nr utworu, liczba utworów, gatunek) - nie przechowywane
            return;
    }
    strncpy(target, (const char*)text, targetSize - 1);
    target[targetSize - 1] = '\0';	//strncpy nie gwarantuje terminatora przy obcięciu
}


/********************************************************************
 * @brief  Przełącza piny I2S ESP32 w high-Z (szyna wolna dla innego źródła)
 *
 * Piny BCK, WS, DATA jako wejścia bez podciągania - ESP32 nie nadaje
 * na wspólną szynę I2S -> DAC. Wołana w pierwszej linii app_main (przed
 * utworzeniem obiektu i logów), w konstruktorze, przy Off, przy utracie
 * łącza ze STM32 i przy power off.
 *
 * @param  [pin_bck] [int] pin BCK
 * @param  [pin_ws] [int] pin WS (LRCK)
 * @param  [pin_data] [int] pin DATA
 *
 * @return [esp_err_t] ESP_OK; błąd gpio_config (log)
 *
 * @note   Statyczna. Gdy obiekt istnieje - stan highZenabled także do
 * 			STM32 (setI2sPinsState); przed utworzeniem obiektu tylko
 * 			log zwykłym printf (pPrintf jeszcze nie ma).
 *******************************************************************/
esp_err_t bt_audio_sink::i2sHighImpedanceEnabled(int pin_bck, int pin_ws, int pin_data)
{
    gpio_config_t io_conf = { };
    io_conf.intr_type = GPIO_INTR_DISABLE;
    io_conf.pin_bit_mask = ((1ULL << pin_bck) | (1ULL << pin_ws) | (1ULL << pin_data));
    io_conf.mode = GPIO_MODE_INPUT;
    io_conf.pull_up_en = GPIO_PULLUP_DISABLE; 
    io_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;
    esp_err_t retVal = gpio_config(&io_conf);
    if (retVal == ESP_OK)
    {
        (pPrintf != nullptr) ? (void)pPrintf->feedPrintf("I2S pins high impedance mode had been initialized.") : (void)printf("I2S pins high impedance mode had been initialized.\n");	//wołana też na samym początku app_main (ochrona I2S) - przed utworzeniem pPrintf log bezpośrednio
        if (bt_audio_sink::instance != nullptr){	//obiekt istnieje (konstruktor po ustawieniu instance, Off) - stan + wysyłka do STM32
            bt_audio_sink::instance->setI2sPinsState(highZenabled);
        }
        //bt_audio_sink::sendToMasterI2sPinsState(highZenabled);
    }
    else
    {
        (pPrintf != nullptr) ? (void)pPrintf->feedPrintf("PROBLEM with I2S pins high impedance mode initialization.") : (void)printf("PROBLEM with I2S pins high impedance mode initialization.\n");	//wołana też na samym początku app_main (ochrona I2S) - przed utworzeniem pPrintf log bezpośrednio
        //A4 (błąd pinów I2S restartował ESP32 w pętli): bez assert - log i błąd dla wywołującego
    }

    return retVal;
}


/********************************************************************
 * @brief  Konstruktor: obiekt BT w stanie Off, piny I2S w high-Z
 *
 * Tworzy kolejkę ramek BT (parser I2C -> task BT), zapamiętuje piny
 * I2S, przełącza je w high-Z, ustawia instance (dla callbacków) i
 * wywołuje btAudioDeviceOff() - STM32 dostaje stan OFF. Obiektów
 * biblioteki NIE tworzy (dopiero pierwsze On).
 *
 * @param  [pin_bck] [int] pin BCK (I2S_PIN_BCK, hwConfigFile.h)
 * @param  [pin_ws] [int] pin WS (I2S_PIN_WS)
 * @param  [pin_data] [int] pin DATA (I2S_PIN_DATA)
 *
 * @note   Jeden obiekt na program (static w taskFunctionsStaticHandlersInit).
 *******************************************************************/
bt_audio_sink::bt_audio_sink(int pin_bck, int pin_ws, int pin_data){
    this->ParserDataToBtAudioQueue = new (std::nothrow) i2cQueue4DynamicData(BT_AUDIO_PARSER_QUEUE_LEN);	//nothrow: przy braku pamięci nullptr -> configASSERT niżej
    configASSERT(this->ParserDataToBtAudioQueue);
    this->pin_bck = pin_bck;
    this->pin_ws = pin_ws;
    this->pin_data = pin_data;
    bt_audio_sink::i2sHighImpedanceEnabled(this->pin_bck, this->pin_ws, this->pin_data);	//klasa sama gwarantuje high-Z pinów I2S do czasu btAudioDeviceOn() (niezależnie od wywołania w app_main)
    bt_audio_sink::instance = this;	//przed btAudioDeviceOff() i przed rejestracją callbacków w btAudioDeviceOn()
    this->btAudioDeviceOff();	//stan początkowy spójny z Off: high-Z (ponownie), highZstateState, btAudioDeviceOn_Off = false; STM32 dostaje OFF, żeby wiedział, co się dzieje
}

/********************************************************************
 * @brief  Destruktor: Off, usunięcie obiektów biblioteki i kolejki
 *
 * W praktyce nie wołany (obiekt statyczny). instance zerowany na końcu -
 * callbacki podczas end() mogą jeszcze korzystać z obiektu.
 *******************************************************************/
bt_audio_sink::~bt_audio_sink(void){
    this->btAudioDeviceOff();
    delete this->a2dp_sink;		//jedyne miejsce usuwania obiektów (delete nullptr jest bezpieczne, gdy On nigdy nie było wywołane)
    this->a2dp_sink = nullptr;
    delete this->i2s;
    this->i2s = nullptr;
    delete this->ParserDataToBtAudioQueue;	//pData ramek zostawionych w kolejce nie są zwalniane - obiekt statyczny, destruktor nie jest wołany
    this->ParserDataToBtAudioQueue = nullptr;
    bt_audio_sink::instance = nullptr;	//dopiero po end() i delete - callbacki podczas end() mogą jeszcze korzystać z instance
    this->pin_bck = -1;
    this->pin_ws = -1;
    this->pin_data = -1;
}

/********************************************************************
 * @brief  Wkłada ramkę BT do kolejki taska BT (bez czekania)
 *
 * Woła parser I2C (ramki ze STM32) i QueueSendDeviceOffRequest().
 *
 * @param  [pvItemToQueue] [i2cFrame_transmitQueue*] ramka (pData z new)
 *
 * @return [BaseType_t] pdTRUE - w kolejce (właściciel pData: task BT);
 * 			pdFALSE - kolejka pełna, pData już zwolniony
 *******************************************************************/
BaseType_t bt_audio_sink::QueueSendDataToBtAudioQueue(i2cFrame_transmitQueue *pvItemToQueue)
{
    return this->ParserDataToBtAudioQueue->QueueSend(pvItemToQueue, 0);	//0: parser I2C nie czeka na pełnej kolejce
}

/********************************************************************
 * @brief  Pobiera ramkę BT z kolejki (task BT)
 *
 * @param  [pvBuffer] [i2cFrame_transmitQueue*] miejsce na ramkę
 * @param  [xTicksToWait] [TickType_t] czas czekania
 *
 * @return [BaseType_t] pdTRUE - ramka pobrana (po użyciu zwolnić
 * 			QueueDeleteDataFormI2cParsingTask)
 *******************************************************************/
BaseType_t bt_audio_sink::QueueReceiveFormI2cParsingTask(i2cFrame_transmitQueue *pvBuffer, TickType_t xTicksToWait)
{
    return this->ParserDataToBtAudioQueue->QueueReceive(pvBuffer, xTicksToWait);
}

/********************************************************************
 * @brief  Zwalnia bufor pData pobranej ramki (task BT, po skopiowaniu ramki)
 *
 * @param  [structWithPointer] [i2cFrame_transmitQueue] ramka z kolejki
 *
 * @return NONE
 *******************************************************************/
void bt_audio_sink::QueueDeleteDataFormI2cParsingTask(i2cFrame_transmitQueue structWithPointer)
{
    this->ParserDataToBtAudioQueue->QueueDeleteDataFromPointer(structWithPointer);
}

/*---------------------------------------------------------------
 * Zlecenie BT Off do taska BT: ramka BT_SUBCOMMAND_CMD_DEVICE_ON_OFF =
 * BT_AUDIO_DEVICE_OFF (jak komenda STM32) do kolejki obiektu BT.
 * Wołane przy utracie łącza ze STM32 (stm32Link::setDown) i przy
 * lokalnym power off (radioPowerOff) - PO high-Z pinów I2S. Samo
 * high-Z nie wystarcza: przy włączonym BT biblioteka przejmuje piny
 * I2S przy ponownym połączeniu telefonu (test 2026-12-15). Off
 * (end(), długie) wykonuje task BT - po ewentualnym On z kolejki.
 * Bez czekania - bezpieczne z dowolnego tasku.
 * Returns:
 * pdTRUE - zlecenie w kolejce (właściciel pData: task BT)
 * pdFALSE - brak pamięci / pełna kolejka (log; pData zwolnił QueueSend)
 *---------------------------------------------------------------*/
BaseType_t bt_audio_sink::QueueSendDeviceOffRequest(void)
{
    i2cFrame_btAudio offFrame = {};	//jak komenda STM32 BT_SUBCOMMAND_CMD_DEVICE_ON_OFF = OFF
    offFrame.btAudioData.btAudioSubcommand = BT_SUBCOMMAND_CMD_DEVICE_ON_OFF;
    offFrame.btAudioData.btAudioUnion.btAudioDeviceOn_Off = BT_AUDIO_DEVICE_OFF;
    seti2cFrame_btAudioHeaderData(&offFrame);	//kompletna ramka (nagłówek, CRC) - task BT nie odróżnia jej od ramki ze STM32
    i2cFrame_transmitQueue queueItem;
    queueItem.pData = new (std::nothrow) char[sizeof(i2cFrame_btAudio)];
    if (queueItem.pData == nullptr)
    {
        pPrintf->feedPrintf("BT audio: Off request - no memory");	//high-Z zrobił już wywołujący
        return pdFALSE;
    }
    memcpy(queueItem.pData, &offFrame, sizeof(i2cFrame_btAudio));
    queueItem.dataSize = sizeof(i2cFrame_btAudio);
    if (this->QueueSendDataToBtAudioQueue(&queueItem) != pdTRUE)
    {
        pPrintf->feedPrintf("BT audio: Off request dropped - queue full");	//pData zwolniła już kolejka (i2cQueue4DynamicData::QueueSend przy błędzie)
        return pdFALSE;
    }
    return pdTRUE;
}

/********************************************************************
 * @brief  Zdejmuje high-Z z pinów I2S przed włączeniem BT
 *
 * Piny przechodzą w GPIO_MODE_DISABLE - właściwą konfigurację I2S
 * zrobi i2s->begin() w btAudioDeviceOn(). Stan highZdisabled do STM32.
 *
 * @return [esp_err_t] ESP_OK; błąd gpio_config (log)
 *
 * @note   Tylko z btAudioDeviceOn() - STM32 przełączył już DAC na BT.
 *******************************************************************/
esp_err_t bt_audio_sink::i2sHighImpedanceDisable(void)
{
    gpio_config_t io_conf = {};
    io_conf.intr_type = GPIO_INTR_DISABLE;
    io_conf.pin_bit_mask = ((1ULL << this->pin_bck) | (1ULL << this->pin_ws) | (1ULL << this->pin_data));
    io_conf.mode = GPIO_MODE_DISABLE;
    esp_err_t retVal = gpio_config(&io_conf);
    if (retVal == ESP_OK)
    {
        pPrintf->feedPrintf("I2S pins high impedance mode had been deinitialized.");
        this->setI2sPinsState(highZdisabled);
        //bt_audio_sink::sendToMasterI2sPinsState(highZdisabled);
    }
    else
    {
        pPrintf->feedPrintf("PROBLEM with I2S pins high impedance mode deinitialization.");
        //A4: bez assert, jak w i2sHighImpedanceEnabled()
    }
    return retVal;
}

/********************************************************************
 * @brief  Kopiuje nazwę telefonu z biblioteki do btConnectionState.peerName
 *
 * Nazwa przychodzi asynchronicznie po połączeniu - dlatego wołana z kilku
 * callbacków (połączenie, AVRC, stan odtwarzacza). Zawsze z '\0'.
 *
 * @return NONE
 *******************************************************************/
void bt_audio_sink::refreshPeerName(void){
    strncpy(this->btConnectionState.peerName, this->a2dp_sink->get_peer_name(), sizeof(this->btConnectionState.peerName) - 1);
    this->btConnectionState.peerName[sizeof(this->btConnectionState.peerName) - 1] = '\0';	//strncpy nie gwarantuje terminatora przy obcięciu
}

/********************************************************************
 * @brief  BT On: radio widoczne dla telefonu, gotowe do grania
 *
 * Kolejność:
 *  1. zdjęcie high-Z z pinów I2S (STM32 już przełączył DAC na BT);
 *  2. przy pierwszym On - utworzenie obiektów biblioteki (I2SStream,
 *     BluetoothA2DPSinkExt) i rejestracja callbacków (tylko raz);
 *  3. konfiguracja I2S (piny z konstruktora) -> stan i2sConfigured;
 *  4. start(BT_AUDIO_NAME) - radio widoczne i połączalne, czeka na
 *     telefon (samo się nie łączy - BLUETOOTH_AUTO_RECONNECTION_WITH_MOBILE);
 *  5. stan ON do STM32 + migawka: połączenie, odtwarzacz, piny I2S.
 *
 * @return NONE
 *
 * @note   Guard: drugie On bez Off - nic (STM32 wysyła On przy każdym
 * 			ReturnInit). Kontekst: task BT (długa operacja).
 *******************************************************************/
void bt_audio_sink::btAudioDeviceOn(void){
    if (this->btConnectionState.btAudioDeviceOn_Off){	//guard: podwójne On (bez Off pomiędzy) - nic nie rób
        return;
    }
    this->i2sHighImpedanceDisable();
    this->setI2sPinsState(i2sNotConfigured);
    //bt_audio_sink::sendToMasterI2sPinsState(i2sNotConfigured);
    if (this->a2dp_sink == nullptr){	//obiekty tworzone RAZ (przy pierwszym On), potem tylko start()/end(false):
										//BluetoothA2DPSink ustawia globalne wskaźniki na siebie (actual_bluetooth_a2dp_sink/common), których stos BT używa - nie może być usuwany przy Off
        //C8 (brak RAM przy włączaniu BT restartował ESP32): bez assert - BT zostaje wyłączony, następne On próbuje od nowa
        if (this->i2s == nullptr){	//nie nullptr: poprzednia próba utworzyła i2s, a zabrakło pamięci na a2dp_sink
            this->i2s = new (std::nothrow) I2SStream();
        }
        if (this->i2s != nullptr){
            this->a2dp_sink = new (std::nothrow) BluetoothA2DPSinkExt(*i2s);
        }
        if (this->a2dp_sink == nullptr){
            pPrintf->feedPrintf("BT audio: device NOT on - no memory");
            bt_audio_sink::i2sHighImpedanceEnabled(this->pin_bck, this->pin_ws, this->pin_data);	//piny I2S z powrotem w high-Z
            this->sendToMasterDeviceOnOffState();	//STM32 dowiaduje się, że BT jest wyłączony
            return;
        }
#if BLUETOOTH_AUTO_RECONNECTION_WITH_MOBILE
        this->a2dp_sink->set_auto_reconnect(true);	//podczas On: łączy z ostatnim telefonem przy start() i ponawia przy zerwaniu łącza; Off (end()) wyłącza auto-reconnect
#else
        this->a2dp_sink->set_auto_reconnect(false);	//radio NIE łączy się samo z telefonem: tylko czeka (connectable/discoverable) na połączenie z telefonu (przełącznik w bt_audio.h)
#endif
        this->a2dp_sink->set_on_connection_state_changed(onConnCallback);
        //this->a2dp_sink->set_on_audio_state_changed_post(onAudioStateCallback); //nie potrzebuję w mojej aplikacji
        this->a2dp_sink->set_avrc_rn_playstatus_callback(onAVRCPlayStatusCallback);
        this->a2dp_sink->set_on_audio_state_changed(onAudioStateCallback);
        this->a2dp_sink->set_avrc_connection_state_callback(onAvrcConnectionStateCallback);
        this->a2dp_sink->set_avrc_rn_volumechange(onVolumeChangeCallback);
        this->a2dp_sink->set_sample_rate_callback(onSampleRateCallback);
        this->a2dp_sink->set_avrc_rn_play_pos_callback(onPlayPosCallback, 1);	//co 1 s (minimum biblioteki; domyślnie 10 s)
        this->a2dp_sink->set_avrc_metadata_callback(onMetadataCallback);
    }
    auto cfg = i2s->defaultConfig();
    cfg.pin_bck = this->pin_bck;
    cfg.pin_ws = this->pin_ws;
    cfg.pin_data = this->pin_data;
    this->i2s->begin(cfg);
    this->setI2sPinsState(i2sConfigured);			//dopiero po begin(cfg)
    //bt_audio_sink::sendToMasterI2sPinsState(i2sConfigured);
#if BLUETOOTH_AUTO_RECONNECTION_WITH_MOBILE
    static const esp_bd_addr_t noAddress = {};
    if (memcmp(this->btConnectionState.peerAddress, noAddress, ESP_BD_ADDR_LEN) != 0){	//znany ostatni telefon (zapamiętany przy CONNECTED)
        this->a2dp_sink->restoreLastConnection(this->btConnectionState.peerAddress);	//end(false) w Off wyczyścił adres w NVS - bez tego brak auto-reconnect po Off -> On
    }
#endif
    this->a2dp_sink->start(BT_AUDIO_NAME);	//po end(false) biblioteka pozwala na ponowny start
    this->btConnectionState.btAudioDeviceOn_Off = true;
    this->sendToMasterDeviceOnOffState();	//wysyła btAudioDeviceOn_Off == true (BT_AUDIO_DEVICE_ON)
    //migawka danych wysyłanych w callbackach - STM32 po ponownym Init BT ma aktualny stan, nawet jeśli wcześniej zgubił ramkę lub się zresetował
    this->sendToMasterConnectionState();
    this->sendToMasterAVRCPlayStatus();
    this->sendToMasterI2sPinsState();
}

/********************************************************************
 * @brief  BT Off: telefon rozłączony, piny I2S w high-Z, stan OFF do STM32
 *
 * Kolejność (gdy BT był włączony):
 *  1. end(false) - rozłączenie telefonu (biblioteka czeka na
 *     DISCONNECTED), wyłączenie A2DP / AVRC i I2S; kontroler BT zostaje,
 *     więc możliwe kolejne On;
 *  2. radio niewidoczne i niepołączalne dla telefonu;
 *  3. stany, których callbacki już nie wyślą (połączenie, odtwarzacz),
 *     wysłane do STM32; dane sesji wyzerowane (adres i nazwa telefonu
 *     zostają);
 * Zawsze (także bez On): high-Z pinów I2S, potem stan OFF do STM32 -
 * STM32 czeka na high-Z przed włączeniem innego źródła.
 *
 * @return NONE
 *
 * @note   Wołana: komenda STM32 (zmiana źródła, power off), utrata
 * 			łącza / power off ESP32 (QueueSendDeviceOffRequest),
 * 			konstruktor. Kontekst: task BT. Typowo ~0,4-0,6 s.
 *******************************************************************/
void bt_audio_sink::btAudioDeviceOff(void){
    if (this->btConnectionState.btAudioDeviceOn_Off){	//guard: Off z konstruktora / podwójne Off / destruktor - BT nie był uruchomiony, nie ma czego zatrzymywać
        this->a2dp_sink->end(false);	//rozłącza telefon, deinit A2DP/AVRC, zatrzymuje task BtAppT, ZATRZYMUJE I2S (out->end());
										//false = kontroler BT i bluedroid zostają -> możliwy ponowny start() (end(true) blokuje BT do resetu)
        esp_bt_gap_set_scan_mode(ESP_BT_NON_CONNECTABLE, ESP_BT_NON_DISCOVERABLE);	//radio niewidoczne i niepołączalne dla telefonu, gdy BT wyłączony (przy start() biblioteka przywraca tryb connectable/discoverable)
        //dane sesji zerowane po end() (żaden callback ich już nie nadpisze); peerAddress/peerName zostają - potrzebne do auto-reconnect przy następnym On
        //dane wysyłane w callbackach: do STM32 tylko wtedy, gdy callback podczas end() ich nie wysłał (callback najpierw zapisuje do struktury, potem wysyła)
        if (this->btConnectionState.onConnCallbackStates != BT_ESP_A2D_CONNECTION_STATE_DISCONNECTED){	//np. CONNECTING przerwane przez end()
            this->btConnectionState.onConnCallbackStates = BT_ESP_A2D_CONNECTION_STATE_DISCONNECTED;
            this->sendToMasterConnectionState();
        }
        if (this->btConnectionState.onAVRCPlayStatusCallbackStates != BT_ESP_AVRC_PLAYBACK_STOPPED){	//biblioteka przy end() nie woła callbacku play status
            this->btConnectionState.onAVRCPlayStatusCallbackStates = BT_ESP_AVRC_PLAYBACK_STOPPED;
            this->sendToMasterAVRCPlayStatus();
        }
        this->btConnectionState.audioState = ESP_A2D_AUDIO_STATE_SUSPEND;
        this->btConnectionState.sampleRate = 0;
        this->btConnectionState.avrcConnected = false;
        this->btConnectionState.volume = 0;
        this->btConnectionState.playPosMs = 0;
        this->btConnectionState.title[0] = '\0';
        this->btConnectionState.artist[0] = '\0';
        this->btConnectionState.album[0] = '\0';
    }
    this->setI2sPinsState(i2sNotConfigured);
    //bt_audio_sink::sendToMasterI2sPinsState(i2sNotConfigured);
    bt_audio_sink::i2sHighImpedanceEnabled(this->pin_bck, this->pin_ws, this->pin_data);
    //highZenabled ustawione i wysłane wewnątrz i2sHighImpedanceEnabled() (przez instance) - przed wysłaniem OFF do STM32
    this->btConnectionState.btAudioDeviceOn_Off = false;
    this->sendToMasterDeviceOnOffState();	//wysyła btAudioDeviceOn_Off == false (BT_AUDIO_DEVICE_OFF)
}

/********************************************************************
 * @brief  Komenda odtwarzacza do telefonu: play (wznów)
 *
 * Wysyłana przez AVRC (naciśnięcie i puszczenie przycisku pilota,
 * ~100 ms - wywołanie blokuje task BT na ten czas).
 *
 * @return NONE
 *
 * @note   BT wyłączony - nic. Telefonu niepołączonego pilnuje STM32
 * 			(esp32BtControl::setAudioCommand) - jeden MCU chroni.
 *******************************************************************/
void bt_audio_sink::btAudioPlay(void){
    if (!this->btConnectionState.btAudioDeviceOn_Off){	//guard: BT wyłączony (przed pierwszym On a2dp_sink == nullptr, po Off AVRC nieaktywne)
        return;
    }
    this->a2dp_sink->play();
}

/********************************************************************
 * @brief  Komenda odtwarzacza do telefonu: stop
 *
 * Wysyłana przez AVRC (naciśnięcie i puszczenie przycisku pilota,
 * ~100 ms - wywołanie blokuje task BT na ten czas).
 *
 * @return NONE
 *
 * @note   BT wyłączony - nic. Telefonu niepołączonego pilnuje STM32
 * 			(esp32BtControl::setAudioCommand) - jeden MCU chroni.
 *******************************************************************/
void bt_audio_sink::btAudioStop(void){
    if (!this->btConnectionState.btAudioDeviceOn_Off){	//guard: BT wyłączony (przed pierwszym On a2dp_sink == nullptr, po Off AVRC nieaktywne)
        return;
    }
    this->a2dp_sink->stop();
}

/********************************************************************
 * @brief  Komenda odtwarzacza do telefonu: pause
 *
 * Wysyłana przez AVRC (naciśnięcie i puszczenie przycisku pilota,
 * ~100 ms - wywołanie blokuje task BT na ten czas).
 *
 * @return NONE
 *
 * @note   BT wyłączony - nic. Telefonu niepołączonego pilnuje STM32
 * 			(esp32BtControl::setAudioCommand) - jeden MCU chroni.
 *******************************************************************/
void bt_audio_sink::btAudioPause(void){
    if (!this->btConnectionState.btAudioDeviceOn_Off){	//guard: BT wyłączony (przed pierwszym On a2dp_sink == nullptr, po Off AVRC nieaktywne)
        return;
    }
    this->a2dp_sink->pause();
}

/********************************************************************
 * @brief  Przełącznik play / pause (BUT3) - decyduje ESP32
 *
 * AVRC nie ma komendy "przełącz", więc radio wybiera play albo pause wg
 * WŁASNEGO stanu playPauseTogglePlaying: gra -> pause, nie gra -> play;
 * po wysłaniu stan się odwraca. Telefon synchronizuje ten stan przez
 * callbacki (pauza / stop / strumień / rozłączenie - opis przy polu
 * w bt_audio.h).
 *
 * @return NONE
 *
 * @note   Znany błąd BT-1 (KONTEKST_ZNANE_BUGI.md): szybkie wznowienie
 * 			na telefonie nie jest wykrywane - pierwsze BUT3 wyśle play.
 * 			Log "PlayPauseToggle -> ..." - diagnostyka.
 *******************************************************************/
void bt_audio_sink::btAudioPlayPauseToggle(void){
    if (!this->btConnectionState.btAudioDeviceOn_Off){	//guard: BT wyłączony (jak w btAudioPause)
        return;
    }
    if (this->playPauseTogglePlaying){	//własny stan przełącznika (nie stan AVRC z telefonu, nie strumień - patrz bt_audio.h)
        pPrintf->feedPrintf("BT audio: PlayPauseToggle -> pause");
        this->a2dp_sink->pause();
        this->playPauseTogglePlaying = false;
    }
    else{
        pPrintf->feedPrintf("BT audio: PlayPauseToggle -> play");
        this->a2dp_sink->play();
        this->playPauseTogglePlaying = true;
    }
}

/********************************************************************
 * @brief  Komenda odtwarzacza do telefonu: następny utwór (BUT4 krótko)
 *
 * Wysyłana przez AVRC (naciśnięcie i puszczenie przycisku pilota,
 * ~100 ms - wywołanie blokuje task BT na ten czas).
 *
 * @return NONE
 *
 * @note   BT wyłączony - nic. Telefonu niepołączonego pilnuje STM32
 * 			(esp32BtControl::setAudioCommand) - jeden MCU chroni.
 *******************************************************************/
void bt_audio_sink::btAudioNext(void){
    if (!this->btConnectionState.btAudioDeviceOn_Off){	//guard: BT wyłączony (przed pierwszym On a2dp_sink == nullptr, po Off AVRC nieaktywne)
        return;
    }
this->a2dp_sink->next();
}
/********************************************************************
 * @brief  Komenda odtwarzacza do telefonu: poprzedni utwór / początek utworu (BUT2 krótko)
 *
 * Wysyłana przez AVRC (naciśnięcie i puszczenie przycisku pilota,
 * ~100 ms - wywołanie blokuje task BT na ten czas).
 *
 * @return NONE
 *
 * @note   BT wyłączony - nic. Telefonu niepołączonego pilnuje STM32
 * 			(esp32BtControl::setAudioCommand) - jeden MCU chroni.
 *******************************************************************/
void bt_audio_sink::btAudioPrevious(void){
    if (!this->btConnectionState.btAudioDeviceOn_Off){	//guard: BT wyłączony (przed pierwszym On a2dp_sink == nullptr, po Off AVRC nieaktywne)
        return;
    }
    this->a2dp_sink->previous();
}

/********************************************************************
 * @brief  Komenda odtwarzacza do telefonu: przewijanie do przodu (BUT4 długo - co 750 ms jedna komenda)
 *
 * Wysyłana przez AVRC (naciśnięcie i puszczenie przycisku pilota,
 * ~100 ms - wywołanie blokuje task BT na ten czas).
 *
 * @return NONE
 *
 * @note   BT wyłączony - nic. Telefonu niepołączonego pilnuje STM32
 * 			(esp32BtControl::setAudioCommand) - jeden MCU chroni.
 *******************************************************************/
void bt_audio_sink::btAudioFastForward(void){
    if (!this->btConnectionState.btAudioDeviceOn_Off){	//guard: BT wyłączony (przed pierwszym On a2dp_sink == nullptr, po Off AVRC nieaktywne)
        return;
    }
    this->a2dp_sink->fast_forward();
}

/********************************************************************
 * @brief  Komenda odtwarzacza do telefonu: przewijanie do tyłu (BUT2 długo - co 750 ms jedna komenda)
 *
 * Wysyłana przez AVRC (naciśnięcie i puszczenie przycisku pilota,
 * ~100 ms - wywołanie blokuje task BT na ten czas).
 *
 * @return NONE
 *
 * @note   BT wyłączony - nic. Telefonu niepołączonego pilnuje STM32
 * 			(esp32BtControl::setAudioCommand) - jeden MCU chroni.
 *******************************************************************/
void bt_audio_sink::btAudioRewind(void){
    if (!this->btConnectionState.btAudioDeviceOn_Off){	//guard: BT wyłączony (przed pierwszym On a2dp_sink == nullptr, po Off AVRC nieaktywne)
        return;
    }
    this->a2dp_sink->rewind();
}