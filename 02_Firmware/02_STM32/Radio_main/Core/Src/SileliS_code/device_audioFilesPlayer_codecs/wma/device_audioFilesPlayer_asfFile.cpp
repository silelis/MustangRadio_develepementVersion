/*
 * device_audioFilesPlayer_asfFile.cpp
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank
 *
 * Format pliku ASF (Microsoft, pliki .wma) - tylko tyle, ile trzeba do grania
 * dźwięku. Kod własny według opisu "Advanced Systems Format", bez biblioteki.
 *
 * BUDOWA: nagłówek (obiekty: GUID, długość, treść), potem pakiety o jednakowej
 * długości. W pakiecie są fragmenty (payload) obiektów różnych strumieni, a
 * obiekt dźwięku to jeden albo kilka bloków kodeka. Każdy obiekt ma czas.
 *
 * SKOKI: pakiety są równe, więc miejsce znajduje wyszukiwanie połówkowe po
 * czasie zapisanym w pakietach - indeks z końca pliku jest niepotrzebny.
 *
 * USZKODZONE PLIKI: zły pakiet jest pomijany, gra od następnego całego obiektu.
 *
 * NIE OBSŁUGUJE: plików zaszyfrowanych (DRM).
 */

#include <SileliS_code/device_audioFilesPlayer_codecs/wma/device_audioFilesPlayer_asfFile.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>

#pragma GCC optimize ("O2")	//także w Debug (-O0)

static constexpr size_t GUID_SIZE = 16;
static constexpr size_t OBJECT_HEADER_SIZE = GUID_SIZE + 8;	//GUID i długość
static const uint8_t GUID_HEADER[] = { 0x30, 0x26, 0xB2, 0x75, 0x8E, 0x66, 0xCF, 0x11, 0xA6, 0xD9, 0x00, 0xAA, 0x00, 0x62, 0xCE, 0x6C };
static const uint8_t GUID_DATA[] = { 0x36, 0x26, 0xB2, 0x75, 0x8E, 0x66, 0xCF, 0x11, 0xA6, 0xD9, 0x00, 0xAA, 0x00, 0x62, 0xCE, 0x6C };
static const uint8_t GUID_FILE_PROPERTIES[] = { 0xA1, 0xDC, 0xAB, 0x8C, 0x47, 0xA9, 0xCF, 0x11, 0x8E, 0xE4, 0x00, 0xC0, 0x0C, 0x20, 0x53, 0x65 };
static const uint8_t GUID_STREAM_PROPERTIES[] = { 0x91, 0x07, 0xDC, 0xB7, 0xB7, 0xA9, 0xCF, 0x11, 0x8E, 0xE6, 0x00, 0xC0, 0x0C, 0x20, 0x53, 0x65 };
static const uint8_t GUID_AUDIO_MEDIA[] = { 0x40, 0x9E, 0x69, 0xF8, 0x4D, 0x5B, 0xCF, 0x11, 0xA8, 0xFD, 0x00, 0x80, 0x5F, 0x5C, 0x44, 0x2B };
static const uint8_t GUID_AUDIO_SPREAD[] = { 0x50, 0xCD, 0xC3, 0xBF, 0x8F, 0x61, 0xCF, 0x11, 0x8B, 0xB2, 0x00, 0xAA, 0x00, 0xB4, 0xE2, 0x20 };
static const uint8_t GUID_ENCRYPTION[] = { 0xFB, 0xB3, 0x11, 0x22, 0x23, 0xBD, 0xD2, 0x11, 0xB4, 0xB7, 0x00, 0xA0, 0xC9, 0x55, 0xFC, 0x6E };
static const uint8_t GUID_ENCRYPTION_EXTENDED[] = { 0x14, 0xE6, 0x8A, 0x29, 0x22, 0x26, 0x17, 0x4C, 0xB9, 0x35, 0xDA, 0xE0, 0x7E, 0xE9, 0x28, 0x9C };

static uint32_t getLe16(const uint8_t *pData) {
	return pData[0] | ((uint32_t) pData[1] << 8);
}

static uint32_t getLe32(const uint8_t *pData) {
	return getLe16(pData) | (getLe16(&pData[2]) << 16);
}

static uint64_t getLe64(const uint8_t *pData) {
	return getLe32(pData) | ((uint64_t) getLe32(&pData[4]) << 32);
}

audioFilesPlayerAsfFile::audioFilesPlayerAsfFile(audioFilesPlayerDecoderFile &file) :
		file(file), format { }, duration(0), streamNumber(0), span(0), spanPacketSize(0), spanChunkSize(0), packetSize(0), packetCount(0), packetsOffset(0), firstTime(0), packet(0),
		position(0), packetEnd(0), payloadsLeft(0), isMultiple(false), lengthTypes(0), payloadLengthType(0), dataOffset(0), dataLeft(0), objectSize(0), objectOffset(0), objectTime(0),
		compressedLeft(0), compressedDelta(0), pBuffer(nullptr), pScrambled(nullptr), bufferSize(0), bufferFill(0), bufferUsed(0), objectRead(0), isObjectGood(false), isBufferReady(false),
		isTimeUsed(false) {
}

audioFilesPlayerAsfFile::~audioFilesPlayerAsfFile(void) {
	free(pBuffer);
	free(pScrambled);
}

/********************************************************************
 * @brief  Czyta nagłówek pliku i ustawia się na początku utworu
 *******************************************************************/
bool audioFilesPlayerAsfFile::open(void) {
	uint8_t header[92];
	uint64_t offset = file.getAudioStart();
	if (!file.isOpen() || (file.read(offset, header, 30) != 30) || (memcmp(header, GUID_HEADER, GUID_SIZE) != 0)) {
		return false;
	}
	const uint64_t headerSize = getLe64(&header[GUID_SIZE]);
	if ((headerSize < 30) || (headerSize > file.getSize() - offset)) {
		return false;
	}
	const uint64_t headerEnd = offset + headerSize;
	offset += 30;
	while ((offset + OBJECT_HEADER_SIZE <= headerEnd) && (file.read(offset, header, OBJECT_HEADER_SIZE) == OBJECT_HEADER_SIZE)) {
		const uint64_t size = getLe64(&header[GUID_SIZE]);
		if ((size < OBJECT_HEADER_SIZE) || (size > headerEnd - offset)) {
			break;	//uszkodzony nagłówek: może wystarczy to, co już jest
		}
		if ((memcmp(header, GUID_ENCRYPTION, GUID_SIZE) == 0) || (memcmp(header, GUID_ENCRYPTION_EXTENDED, GUID_SIZE) == 0)) {
			return false;
		}
		if ((memcmp(header, GUID_FILE_PROPERTIES, GUID_SIZE) == 0) && (size >= 104) && (file.read(offset + 92, header, 8) == 8)) {
			packetSize = getLe32(header);
			if (packetSize != getLe32(&header[4])) {	//najmniejszy i największy: bez równych pakietów nie da się ich znaleźć
				return false;
			}
		} else if ((memcmp(header, GUID_STREAM_PROPERTIES, GUID_SIZE) == 0) && (streamNumber == 0)) {	//pierwszy strumień dźwięku
			(void) readStreamProperties(offset + OBJECT_HEADER_SIZE, size - OBJECT_HEADER_SIZE);
		}
		offset += size;
	}
	if ((streamNumber == 0) || (packetSize < 16) || (packetSize > MAX_BUFFER_SIZE) || (file.read(headerEnd, header, 50) != 50) || (memcmp(header, GUID_DATA, GUID_SIZE) != 0)) {
		return false;
	}
	packetsOffset = headerEnd + 50;
	const uint64_t packetsInFile = (file.getSize() - packetsOffset + packetSize - 1) / packetSize;	//ostatni może być ucięty
	const uint64_t packetsInHeader = getLe64(&header[40]);
	packetCount = (uint32_t) (((packetsInHeader > 0) && (packetsInHeader < packetsInFile)) ? packetsInHeader : packetsInFile);

	bufferSize = (span > 1) ? (span * spanPacketSize) : format.blockAlign;
	if ((format.blockAlign == 0) || (bufferSize < format.blockAlign) || (bufferSize > MAX_BUFFER_SIZE)) {
		return false;
	}
	pBuffer = (uint8_t*) malloc(bufferSize);
	pScrambled = (span > 1) ? (uint8_t*) malloc(bufferSize) : nullptr;
	if ((pBuffer == nullptr) || ((span > 1) && (pScrambled == nullptr))) {
		return false;
	}

	//Czas utworu z pakietów: długość w nagłówku bywa zła, a plik ucięty
	static constexpr uint32_t MAX_SEARCH = 64;	//pakietów; dalej już nie szukać dźwięku
	uint32_t i = 0;
	while ((i < packetCount) && (i < MAX_SEARCH) && !getPacketTime(i, firstTime)) {
		i++;
	}
	if ((i == packetCount) || (i == MAX_SEARCH)) {
		return false;
	}
	uint32_t lastTime = firstTime;
	for (i = 1; (i <= packetCount) && (i <= MAX_SEARCH); i++) {
		if (!openPacket(packetCount - i)) {
			continue;
		}
		bool isFound = false;
		while (nextPayload()) {
			const uint32_t objects = (compressedLeft > 0) ? (compressedLeft / (objectSize + 1)) : 0;	//następne krótkie obiekty w tym fragmencie
			const uint64_t end = (uint64_t) objectTime + (uint64_t) objects * compressedDelta + (uint64_t) objectSize * 1000 / format.byteRate;
			if ((end > lastTime) && (end < NO_TIME)) {
				lastTime = (uint32_t) end;
				isFound = true;
			}
			compressedLeft = 0;	//następny fragment, nie następny krótki obiekt
		}
		if (isFound) {
			break;
		}
	}
	duration = lastTime - firstTime;
	restart(0);
	return duration > 0;
}

/********************************************************************
 * @brief  Opis strumienia; zapamiętuje go tylko, gdy to dźwięk
 *******************************************************************/
bool audioFilesPlayerAsfFile::readStreamProperties(uint64_t offset, uint64_t size) {
	uint8_t data[54 + 18 + MAX_EXTRA_SIZE];
	const size_t count = (size < sizeof(data)) ? (size_t) size : sizeof(data);
	if ((count < 54 + 16) || (file.read(offset, data, count) != count) || (memcmp(data, GUID_AUDIO_MEDIA, GUID_SIZE) != 0)) {
		return false;
	}
	const uint32_t formatSize = getLe32(&data[40]);
	const uint32_t spreadSize = getLe32(&data[44]);
	const uint32_t flags = getLe16(&data[48]);
	if ((formatSize < 16) || (formatSize > size - 54) || ((flags & 0x8000) != 0) || ((flags & 0x7F) == 0)) {	//0x8000: zaszyfrowany
		return false;
	}
	const uint8_t *pFormat = &data[54];	//WAVEFORMATEX
	format.formatTag = (uint16_t) getLe16(pFormat);
	format.channels = (uint16_t) getLe16(&pFormat[2]);
	format.sampleRate = getLe32(&pFormat[4]);
	format.byteRate = getLe32(&pFormat[8]);
	format.blockAlign = (uint16_t) getLe16(&pFormat[12]);
	format.extraSize = 0;
	if (formatSize > 18) {
		const uint32_t extraSize = getLe16(&pFormat[16]);
		const size_t inFormat = formatSize - 18;
		const size_t inData = count - (54 + 18);
		format.extraSize = (extraSize < inFormat) ? extraSize : inFormat;
		format.extraSize = (format.extraSize < inData) ? format.extraSize : inData;
		memcpy(format.extra, &pFormat[18], format.extraSize);
	}
	if (format.byteRate == 0) {
		return false;
	}
	uint8_t spread[5];
	if ((memcmp(&data[GUID_SIZE], GUID_AUDIO_SPREAD, GUID_SIZE) == 0) && (spreadSize >= sizeof(spread)) && ((uint64_t) formatSize + spreadSize <= size - 54)
			&& (file.read(offset + 54 + formatSize, spread, sizeof(spread)) == sizeof(spread))) {
		span = spread[0];
		spanPacketSize = getLe16(&spread[1]);
		spanChunkSize = getLe16(&spread[3]);
		if ((spanChunkSize == 0) || (spanPacketSize / spanChunkSize <= 1) || (spanPacketSize % spanChunkSize != 0)) {
			span = 0;	//bez przeplotu
		}
	}
	streamNumber = (uint8_t) (flags & 0x7F);
	return true;
}

/********************************************************************
 * @brief  Czyta liczbę, której długość podaje 2-bitowy typ
 *
 * @param  [type] [uint8_t] 0 = nie ma jej (0), 1 = 1 B, 2 = 2 B, 3 = 4 B
 *******************************************************************/
bool audioFilesPlayerAsfFile::readLength(uint64_t &offset, uint64_t end, uint8_t type, uint32_t &value) {
	uint8_t data[4] = { };
	type &= 3;
	const size_t size = (type == 3) ? 4 : type;
	if ((offset + size > end) || (file.read(offset, data, size) != size)) {
		return false;
	}
	value = getLe32(data);
	offset += size;
	return true;
}

/********************************************************************
 * @brief  Czyta nagłówek pakietu
 *
 * @return [bool] false - nie ma go albo jest uszkodzony
 *******************************************************************/
bool audioFilesPlayerAsfFile::openPacket(uint32_t newPacket) {
	payloadsLeft = 0;
	compressedLeft = 0;
	if (newPacket >= packetCount) {
		return false;
	}
	uint64_t offset = packetsOffset + (uint64_t) newPacket * packetSize;
	uint64_t end = offset + packetSize;
	uint8_t data[2];
	uint32_t length, sequence, padding;
	if (file.read(offset, data, 1) != 1) {
		return false;
	}
	if ((data[0] & 0x80) != 0) {	//dane do korekcji błędów
		if ((data[0] & 0x60) != 0) {
			return false;
		}
		offset += 1 + (data[0] & 0x0F);
	}
	if (file.read(offset, data, 2) != 2) {
		return false;
	}
	offset += 2;
	const uint8_t flags = data[0];
	lengthTypes = data[1];
	if (!readLength(offset, end, flags >> 5, length) || !readLength(offset, end, flags >> 1, sequence) || !readLength(offset, end, flags >> 3, padding)) {
		return false;
	}
	if ((length > 0) && (length < packetSize)) {	//krótszy pakiet: reszta to wypełnienie
		end -= packetSize - length;
	}
	offset += 6;	//czas wysłania i czas trwania
	isMultiple = (flags & 0x01) != 0;
	if (isMultiple) {
		if (file.read(offset, data, 1) != 1) {
			return false;
		}
		offset++;
		payloadsLeft = data[0] & 0x3F;
		payloadLengthType = data[0] >> 6;
	} else {
		payloadsLeft = 1;
	}
	if ((offset >= end) || (padding >= end - offset)) {
		payloadsLeft = 0;
		return false;
	}
	position = offset;
	packetEnd = end - padding;
	return true;
}

/********************************************************************
 * @brief  Następny fragment naszego strumienia w bieżącym pakiecie
 *
 * @return [bool] false - w pakiecie nie ma już fragmentów (albo jest uszkodzony)
 *******************************************************************/
bool audioFilesPlayerAsfFile::nextPayload(void) {
	uint8_t data[8];
	if (compressedLeft > 0) {	//następny krótki obiekt w tym samym fragmencie
		if ((file.read(dataOffset, data, 1) != 1) || (data[0] == 0) || ((uint32_t) data[0] + 1 > compressedLeft)) {
			compressedLeft = 0;
		} else {
			objectTime += compressedDelta;
			objectSize = data[0];
			dataOffset++;
			dataLeft = objectSize;
			compressedLeft -= objectSize + 1;
			return true;
		}
	}
	while (payloadsLeft > 0) {
		payloadsLeft--;
		uint32_t number, replicated, length;
		if ((position >= packetEnd) || (file.read(position, data, 1) != 1)) {
			break;
		}
		position++;
		const uint8_t stream = data[0] & 0x7F;
		if (!readLength(position, packetEnd, lengthTypes >> 4, number) || !readLength(position, packetEnd, lengthTypes >> 2, objectOffset)
				|| !readLength(position, packetEnd, lengthTypes, replicated) || (replicated > packetEnd - position)) {
			break;
		}
		if (replicated >= 8) {
			if (file.read(position, data, 8) != 8) {
				break;
			}
			objectSize = getLe32(data);
			objectTime = getLe32(&data[4]);
		} else if (replicated == 1) {	//krótkie obiekty: objectOffset to ich czas
			if (file.read(position, data, 1) != 1) {
				break;
			}
			compressedDelta = data[0];
			objectTime = objectOffset;
			objectOffset = 0;
		} else {
			break;	//bez rozmiaru i czasu obiektu
		}
		position += replicated;
		if (!isMultiple) {
			length = (uint32_t) (packetEnd - position);
		} else if (!readLength(position, packetEnd, payloadLengthType, length) || (length > packetEnd - position)) {
			break;
		}
		dataOffset = position;
		dataLeft = length;
		position += length;
		if ((stream != streamNumber) || (length == 0)) {
			continue;
		}
		if (replicated == 1) {
			if ((file.read(dataOffset, data, 1) != 1) || (data[0] == 0) || ((uint32_t) data[0] + 1 > length)) {
				continue;
			}
			objectSize = data[0];
			dataOffset++;
			dataLeft = objectSize;
			compressedLeft = length - objectSize - 1;
		}
		return true;
	}
	payloadsLeft = 0;
	return false;
}

/********************************************************************
 * @brief  Czas pierwszego fragmentu naszego strumienia w pakiecie
 *******************************************************************/
bool audioFilesPlayerAsfFile::getPacketTime(uint32_t packetIndex, uint32_t &time) {
	if (!openPacket(packetIndex) || !nextPayload()) {
		return false;
	}
	time = objectTime;
	return true;
}

/********************************************************************
 * @brief  Zaczyna czytanie od podanego pakietu
 *******************************************************************/
void audioFilesPlayerAsfFile::restart(uint32_t newPacket) {
	packet = newPacket;
	payloadsLeft = 0;
	compressedLeft = 0;
	dataLeft = 0;
	bufferFill = 0;
	isObjectGood = false;
	isBufferReady = false;
}

void audioFilesPlayerAsfFile::seek(uint32_t time) {
	uint32_t first = 0;	//ten zaczyna się na pewno nie za późno
	uint32_t last = packetCount;	//ten na pewno za późno
	while (last - first > 1) {
		const uint32_t middle = first + (last - first) / 2;
		uint32_t found = middle;
		uint32_t packetTime = 0;
		while ((found < last) && !getPacketTime(found, packetTime)) {	//pakiet bez dźwięku albo uszkodzony: następny
			found++;
		}
		if ((found < last) && ((packetTime < firstTime) || (packetTime - firstTime <= time))) {
			first = found;
		} else {
			last = middle;
		}
	}
	restart(first);
}

/********************************************************************
 * @brief  Składa następny blok kodeka z fragmentów
 *
 * @note   Obiekt bez początku albo z dziurą jest pomijany.
 *******************************************************************/
const uint8_t *audioFilesPlayerAsfFile::readBlock(uint32_t &time) {
	time = NO_TIME;
	while (true) {
		if (isBufferReady && (bufferUsed + format.blockAlign <= bufferSize)) {
			const uint8_t *pBlock = &pBuffer[bufferUsed];
			bufferUsed += format.blockAlign;
			if (!isTimeUsed) {
				isTimeUsed = true;
				time = (objectTime > firstTime) ? (objectTime - firstTime) : 0;
			}
			return pBlock;
		}
		if (isBufferReady) {
			isBufferReady = false;
			bufferFill = 0;
		}
		if (dataLeft == 0) {
			while (!nextPayload()) {
				if (packet >= packetCount) {
					return nullptr;
				}
				(void) openPacket(packet++);	//uszkodzony: payloadsLeft = 0, następny
			}
			if (objectOffset == 0) {	//początek obiektu
				isObjectGood = true;
				isTimeUsed = false;
				objectRead = 0;
				bufferFill = 0;
			} else if (objectOffset != objectRead) {
				isObjectGood = false;
			}
			if (!isObjectGood) {
				dataLeft = 0;
				continue;
			}
		}
		uint8_t *pTarget = (span > 1) ? pScrambled : pBuffer;
		const uint32_t part = (dataLeft < bufferSize - bufferFill) ? dataLeft : (bufferSize - bufferFill);
		if (file.read(dataOffset, &pTarget[bufferFill], part) != part) {
			dataLeft = 0;
			isObjectGood = false;
			continue;
		}
		dataOffset += part;
		dataLeft -= part;
		objectRead += part;
		bufferFill += part;
		if (bufferFill < bufferSize) {
			continue;
		}
		if (span > 1) {	//części bloku są zapisane na przemian
			const uint32_t chunks = spanPacketSize / spanChunkSize;
			for (uint32_t i = 0; i < span * chunks; i++) {
				memcpy(&pBuffer[i * spanChunkSize], &pScrambled[(i / span + (i % span) * chunks) * spanChunkSize], spanChunkSize);
			}
		}
		isBufferReady = true;
		bufferUsed = 0;
	}
}
