#pragma once

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "bt_audio/bt_audio.h"

extern bt_audio_sink *pBtAudio;	//obiekt BT (tasksFunctions.cpp: taskFunctionsStaticHandlersInit) - parser I2C, app_main

void btAudioReceivedDataParser(void *btAudioObject);
