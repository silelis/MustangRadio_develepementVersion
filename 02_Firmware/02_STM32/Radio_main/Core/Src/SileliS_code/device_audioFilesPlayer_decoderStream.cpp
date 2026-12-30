/*
 * device_audioFilesPlayer_decoderStream.cpp
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Bufor wejściowy między odtwarzaczem a biblioteką, która sama prosi o dane.
 *
 * PO CO: odtwarzacz podaje kawałek pliku (co najmniej 4096 B) i czeka na
 * dźwięk. Ramka FLAC albo strona OGG bywa większa, a biblioteka nie umie
 * przerwać w połowie i poczekać. Dlatego dane najpierw zbierają się tutaj, a
 * biblioteka rusza dopiero, gdy ma pewny zapas.
 *
 * ILE BAJTÓW ODDAĆ ODTWARZACZOWI (bytesUsed): co najmniej 1 - zero oznacza dla
 * niego koniec pliku. Na końcu pliku wszystko jest już w buforze, a dźwięku
 * zostało jeszcze na kilka wywołań: wtedy oddaje po 1 bajcie, a resztę razem z
 * ostatnim dźwiękiem.
 *
 * SKUTEK UBOCZNY: miejsce w pliku wyprzedza dźwięk o zawartość bufora - po
 * wznowieniu przepada zwykle 0,1 - 0,5 s utworu.
 */

#include <SileliS_code/device_audioFilesPlayer_decoderStream.h>
#include <assert.h>
#include <string.h>
#include <new>

audioFilesPlayerDecoderStream::audioFilesPlayerDecoderStream(void) :
		headerSize(0), pInput(nullptr), inputSize(0), inputFill(0), inputUsed(0), copiedAhead(0), skipBytes(0), usedBytes(0), decodedSamples(0), isStarted(false), isRestartNeeded(false),
		isFileEnd(false) {
}

audioFilesPlayerDecoderStream::~audioFilesPlayerDecoderStream(void) {
	delete[] pInput;
}

/********************************************************************
 * @brief  Przydziela bufor wejściowy - raz, w konstruktorze kodeka
 *
 * @param  [size] [size_t] największa porcja pliku, jakiej biblioteka
 * 			potrzebuje na jedno decodeStream()
 *
 * @return [bool] false - brak pamięci
 *******************************************************************/
bool audioFilesPlayerDecoderStream::allocateInput(size_t size) {
	assert(pInput == nullptr);
	pInput = new (std::nothrow) uint8_t[size + EXTRA_SIZE];
	inputSize = (pInput != nullptr) ? size : 0;
	return pInput != nullptr;
}

/********************************************************************
 * @brief  Nowe miejsce w pliku - resztę robi następne decodeFrame(), bo
 * 			dopiero ono dostaje dane i zna czas utworu
 *******************************************************************/
void audioFilesPlayerDecoderStream::reset(void) {
	isStarted = false;
}

/********************************************************************
 * @brief  Zbiera dane, a gdy jest ich dość - dekoduje kawałek dźwięku
 *
 * @param  jak audioFilesPlayerDecoderSwitch::decodeFrame()
 *
 * @return NONE
 *******************************************************************/
void audioFilesPlayerDecoderStream::decodeFrame(const uint8_t *pData, size_t size, int16_t *pPcm, frame_t *pFrame) {
	assert(pData);
	assert(pPcm);
	assert(pFrame);
	assert(pInput);
	if (!isStarted) {
		isStarted = true;
		isRestartNeeded = true;
		isFileEnd = false;
		inputFill = 0;
		inputUsed = 0;
		copiedAhead = 0;
		usedBytes = 0;
		decodedSamples = 0;
		skipBytes = (audioFilesPlayerDecoderFile::getPlayedSamples() == 0) ? headerSize : 0;	//początek pliku; po skoku i wznowieniu dane są już za nagłówkiem
	}
	if (skipBytes > 0) {
		pFrame->bytesUsed = (skipBytes < size) ? (size_t) skipBytes : size;
		skipBytes -= pFrame->bytesUsed;
		return;
	}
	const bool isLastPart = size < MIN_INPUT_SIZE;	//tak odtwarzacz oznacza koniec pliku
	if (inputUsed > 0) {
		inputFill -= inputUsed;
		memmove(pInput, &pInput[inputUsed], inputFill);
		inputUsed = 0;
	}
	const size_t space = (inputFill < inputSize) ? (inputSize - inputFill) : 0;
	size_t count = ((size - copiedAhead) < space) ? (size - copiedAhead) : space;
	if ((count == 0) && (copiedAhead == 0) && (size > 0) && (inputFill < inputSize + EXTRA_SIZE)) {
		count = 1;	//bufor pełny, a choć jeden bajt trzeba oddać
	}
	memcpy(&pInput[inputFill], &pData[copiedAhead], count);
	inputFill += count;
	copiedAhead += count;
	isFileEnd = isLastPart && (copiedAhead == size);
	if (isFileEnd || (inputFill >= inputSize)) {
		if (isRestartNeeded) {
			isRestartNeeded = false;
			restartStream();
		}
		const size_t usedBefore = inputUsed;
		decodeStream(pPcm, pFrame);
		usedBytes += inputUsed - usedBefore;
		decodedSamples += pFrame->samples;
		if (decodedSamples > 0) {
			pFrame->bitrate = (uint16_t) (usedBytes * 8 * pFrame->sampleRate / decodedSamples / 1000);
		}
		if (isFileEnd) {	//wszystkie dane są już tutaj: oddawać po bajcie, dopóki jest dźwięk
			const bool isDone = (pFrame->samples == 0) && ((getInputSize() == 0) || (inputUsed == usedBefore));
			pFrame->bytesUsed = isDone ? size : ((size > 0) ? 1 : 0);
			copiedAhead -= pFrame->bytesUsed;
			return;
		}
	}
	const size_t limit = (size > LAST_PART_SIZE) ? (size - LAST_PART_SIZE) : 1;	//także na końcu pliku: gdy odtwarzacz nie ma już bajtów, kończy grać, a biblioteka może mieć jeszcze dźwięk
	pFrame->bytesUsed = (copiedAhead < limit) ? copiedAhead : limit;
	if ((pFrame->samples == 0) && (copiedAhead < limit)) {
		pFrame->bytesUsed = 1;	//resztę odda razem z dźwiękiem: odtwarzacz liczy długość skoku (FF / FR) tylko z wywołań z dźwiękiem
	}
	copiedAhead -= pFrame->bytesUsed;
}

/********************************************************************
 * @brief  Oznacza bajty wejścia jako zużyte
 *******************************************************************/
void audioFilesPlayerDecoderStream::useInput(size_t size) {
	assert(size <= getInputSize());
	inputUsed += size;
}

/********************************************************************
 * @brief  Kopiuje dane dla biblioteki i oznacza je jako zużyte
 *
 * @return [size_t] ile skopiowano; mniej niż size - więcej nie ma
 *******************************************************************/
size_t audioFilesPlayerDecoderStream::readInput(void *pBuffer, size_t size) {
	const size_t count = (size < getInputSize()) ? size : getInputSize();
	memcpy(pBuffer, getInput(), count);
	inputUsed += count;
	return count;
}
