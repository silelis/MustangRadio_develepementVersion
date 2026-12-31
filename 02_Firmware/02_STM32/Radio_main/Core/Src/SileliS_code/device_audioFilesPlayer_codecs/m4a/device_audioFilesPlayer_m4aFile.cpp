/*
 * device_audioFilesPlayer_m4aFile.cpp
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Format pliku MP4 / M4A (ISO 14496-12) - tylko tyle, ile trzeba do grania.
 * Kod własny, bez biblioteki.
 *
 * BUDOWA: plik składa się z atomów (długość, nazwa, treść). Opis ścieżki jest w
 * moov / trak / mdia / minf / stbl, dźwięk w mdat - ramki bez żadnych
 * znaczników, ich miejsca i długości są tylko w tabelach stbl.
 *
 * PAMIĘĆ: tabele zostają na nośniku, w RAM-ie jest po 256 B każdej. Dla
 * godzinnego pliku całe zajęłyby kilkaset KB.
 *
 * PLIK W KAWAŁKACH (moof, np. zapis transmisji): moov nie ma tabel ramek, są w
 * każdym kawałku. Przy otwarciu odtwarzacz przechodzi po nagłówkach kawałków i
 * zapamiętuje ich miejsca (16 B na kawałek).
 *
 * NIE OBSŁUGUJE: tabeli stz2.
 */

#include <SileliS_code/device_audioFilesPlayer_codecs/m4a/device_audioFilesPlayer_m4aFile.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>

static constexpr uint32_t atomName(const char (&name)[5]) {
	return ((uint32_t) (uint8_t) name[0] << 24) | ((uint32_t) (uint8_t) name[1] << 16) | ((uint32_t) (uint8_t) name[2] << 8) | (uint8_t) name[3];
}

audioFilesPlayerM4aFile::audioFilesPlayerM4aFile(audioFilesPlayerDecoderFile &file) :
		file(file), codec(CODEC_NONE), config { }, configSize(0), timeScale(0), frameCount(0), fixedFrameSize(0), isOffset64(false), times { }, groups { }, sizes { }, offsets { }, frame(0), chunk(0),
		groupIndex(0), framesLeft(0), frameOffset(0), trackId(0), pFragments(nullptr), fragmentCount(0), fragment(0), frameDuration(0), trackFrameSize(0), trafEnd(0), nextRunOffset(0),
		baseOffset(0), runFields(0), runSizeField(0), runFrame(0) {
}

audioFilesPlayerM4aFile::~audioFilesPlayerM4aFile(void) {
	free(pFragments);
}

uint32_t audioFilesPlayerM4aFile::getBe32(const uint8_t *pData) {
	return ((uint32_t) pData[0] << 24) | ((uint32_t) pData[1] << 16) | ((uint32_t) pData[2] << 8) | pData[3];
}

/********************************************************************
 * @brief  Czyta nagłówek atomu
 *
 * @return [bool] false - koniec albo zła długość
 *******************************************************************/
bool audioFilesPlayerM4aFile::readAtom(uint64_t offset, uint64_t end, uint32_t &type, uint64_t &dataOffset, uint64_t &nextOffset) {
	uint8_t header[16];
	if ((offset + 8 > end) || (file.read(offset, header, 8) != 8)) {
		return false;
	}
	uint64_t size = getBe32(header);
	type = getBe32(&header[4]);
	dataOffset = offset + 8;
	if (size == 1) {	//długość 64-bitowa za nazwą
		if (file.read(offset + 8, &header[8], 8) != 8) {
			return false;
		}
		size = ((uint64_t) getBe32(&header[8]) << 32) | getBe32(&header[12]);
		dataOffset += 8;
	} else if (size == 0) {	//do końca
		size = end - offset;
	}
	if ((size < dataOffset - offset) || (size > end - offset)) {
		return false;
	}
	nextOffset = offset + size;
	return true;
}

bool audioFilesPlayerM4aFile::findAtom(uint64_t offset, uint64_t end, uint32_t type, uint64_t &dataOffset, uint64_t &dataEnd) {
	uint32_t found;
	while (readAtom(offset, end, found, dataOffset, dataEnd)) {
		if (found == type) {
			return true;
		}
		offset = dataEnd;
	}
	return false;
}

bool audioFilesPlayerM4aFile::open(void) {
	uint64_t moov, moovEnd, track, trackEnd;
	if (!file.isOpen() || !findAtom(file.getAudioStart(), file.getSize(), atomName("moov"), moov, moovEnd)) {
		return false;
	}
	const uint64_t moovStart = moov;
	while (findAtom(moov, moovEnd, atomName("trak"), track, trackEnd)) {	//w pliku z filmem pierwsza bywa ścieżka obrazu
		if (openTrack(track, trackEnd)) {
			return ((frameCount > 0) || openFragments(moovStart, moovEnd)) && seek(0, 1);
		}
		moov = trackEnd;
	}
	return false;
}

/********************************************************************
 * @brief  Sprawdza ścieżkę i zapamiętuje, gdzie są jej tabele
 *
 * @return [bool] false - to nie dźwięk albo nieobsługiwany
 *******************************************************************/
bool audioFilesPlayerM4aFile::openTrack(uint64_t offset, uint64_t end) {
	uint64_t mdia, mdiaEnd, data, dataEnd, stbl, stblEnd;
	uint8_t buffer[24];
	if (!findAtom(offset, end, atomName("mdia"), mdia, mdiaEnd) || !findAtom(mdia, mdiaEnd, atomName("hdlr"), data, dataEnd) || (file.read(data, buffer, 12) != 12)
			|| (getBe32(&buffer[8]) != atomName("soun"))) {
		return false;
	}
	if (!findAtom(mdia, mdiaEnd, atomName("mdhd"), data, dataEnd) || (file.read(data, buffer, 24) != 24)) {
		return false;
	}
	timeScale = getBe32(&buffer[(buffer[0] == 1) ? 20 : 12]);	//wersja 1: daty 64-bitowe
	if ((timeScale == 0) || !findAtom(offset, end, atomName("tkhd"), data, dataEnd) || (file.read(data, buffer, 24) != 24)) {
		return false;
	}
	trackId = getBe32(&buffer[(buffer[0] == 1) ? 20 : 12]);
	if ( !findAtom(mdia, mdiaEnd, atomName("minf"), data, dataEnd) || !findAtom(data, dataEnd, atomName("stbl"), stbl, stblEnd)) {
		return false;
	}
	if (!findAtom(stbl, stblEnd, atomName("stsd"), data, dataEnd) || !openCodec(data + 8, dataEnd)) {
		return false;
	}
	if (!findAtom(stbl, stblEnd, atomName("stsz"), data, dataEnd) || (file.read(data, buffer, 12) != 12)) {
		return false;
	}
	fixedFrameSize = getBe32(&buffer[4]);
	frameCount = getBe32(&buffer[8]);
	sizes.offset = data + 12;
	sizes.count = (fixedFrameSize == 0) ? frameCount : 0;
	sizes.cacheCount = 0;
	if (frameCount == 0) {	//plik w kawałkach
		return true;
	}
	isOffset64 = !openTable(stbl, stblEnd, atomName("stco"), offsets);
	return (frameCount > 0) && ((uint64_t) sizes.count * 4 <= dataEnd - sizes.offset) && (!isOffset64 || openTable(stbl, stblEnd, atomName("co64"), offsets))
			&& openTable(stbl, stblEnd, atomName("stts"), times) && openTable(stbl, stblEnd, atomName("stsc"), groups);
}

/********************************************************************
 * @brief  Czyta opis kodeka (atom stsd bez 8 B nagłówka)
 *******************************************************************/
bool audioFilesPlayerM4aFile::openCodec(uint64_t offset, uint64_t end) {
	uint32_t type;
	uint64_t data, dataEnd, extra, extraEnd;
	uint8_t buffer[28];
	if (!readAtom(offset, end, type, data, dataEnd) || (file.read(data, buffer, sizeof(buffer)) != sizeof(buffer))) {
		return false;
	}
	data += 28;
	const uint8_t version = buffer[9];	//QuickTime: dłuższy opis
	data += (version == 1) ? 16 : ((version == 2) ? 36 : 0);
	if (type == atomName("alac")) {
		if (!findAtom(data, dataEnd, atomName("alac"), extra, extraEnd)) {
			return false;
		}
		extra += 4;	//wersja i flagi
		configSize = (extraEnd - extra < MAX_CONFIG_SIZE) ? (size_t) (extraEnd - extra) : MAX_CONFIG_SIZE;
		codec = CODEC_ALAC;
		return file.read(extra, config, configSize) == configSize;
	}
	if (type != atomName("mp4a")) {
		return false;
	}
	if (!findAtom(data, dataEnd, atomName("esds"), extra, extraEnd)) {
		uint64_t wave, waveEnd;	//QuickTime: esds głębiej
		if (!findAtom(data, dataEnd, atomName("wave"), wave, waveEnd) || !findAtom(wave, waveEnd, atomName("esds"), extra, extraEnd)) {
			return false;
		}
	}
	uint8_t esds[128];
	extra += 4;
	const size_t size = (extraEnd - extra < sizeof(esds)) ? (size_t) (extraEnd - extra) : sizeof(esds);
	if (file.read(extra, esds, size) != size) {
		return false;
	}
	//opisy jeden w drugim: 3 (strumień) -> 4 (dekoder, bajt 0x40 = AAC) -> 5 (AudioSpecificConfig)
	size_t i = 0;
	while (i < size) {
		const uint8_t tag = esds[i++];
		size_t length = 0;
		for (int k = 0; (k < 4) && (i < size); k++) {
			const uint8_t part = esds[i++];
			length = (length << 7) | (part & 0x7F);
			if ((part & 0x80) == 0) {
				break;
			}
		}
		if (tag == 3) {
			if (i + 3 > size) {
				return false;
			}
			const uint8_t flags = esds[i + 2];
			i += 3;
			i += ((flags & 0x80) != 0) ? 2 : 0;
			if (((flags & 0x40) != 0) && (i < size)) {
				i += 1 + esds[i];
			}
			i += ((flags & 0x20) != 0) ? 2 : 0;
		} else if (tag == 4) {
			if ((i + 13 > size) || ((esds[i] != 0x40) && (esds[i] != 0x67))) {	//0x67 = AAC LC z MPEG-2; np. MP3 w MP4: nie
				return false;
			}
			i += 13;
		} else if (tag == 5) {
			if ((length == 0) || (length > MAX_CONFIG_SIZE) || (i + length > size)) {
				return false;
			}
			memcpy(config, &esds[i], length);
			configSize = length;
			codec = CODEC_AAC;
			return true;
		} else {
			i += length;
		}
	}
	return false;
}

/********************************************************************
 * @brief  Tabela z liczbą wpisów na początku (stco, co64, stts, stsc)
 *******************************************************************/
bool audioFilesPlayerM4aFile::openTable(uint64_t offset, uint64_t end, uint32_t type, table_t &table) {
	uint64_t data, dataEnd;
	uint8_t buffer[8];
	if (!findAtom(offset, end, type, data, dataEnd) || (dataEnd - data < 8) || (file.read(data, buffer, 8) != 8)) {
		return false;
	}
	const uint32_t entrySize = (type == atomName("stsc")) ? 12 : ((type == atomName("stco")) ? 4 : 8);
	table.offset = data + 8;
	table.count = getBe32(&buffer[4]);
	table.cacheCount = 0;
	return (table.count > 0) && ((uint64_t) table.count * entrySize <= dataEnd - table.offset);
}

/********************************************************************
 * @brief  Liczba 32-bitowa z tabeli
 *
 * @param  [index] [uint32_t] numer LICZBY (nie wpisu)
 *******************************************************************/
bool audioFilesPlayerM4aFile::readTable(table_t &table, uint32_t index, uint32_t &value) {
	if ((index < table.cacheFirst) || (index >= table.cacheFirst + table.cacheCount)) {
		table.cacheFirst = index;
		table.cacheCount = (uint32_t) (file.read(table.offset + (uint64_t) index * 4, table.cache, sizeof(table.cache)) / 4);
		if (table.cacheCount == 0) {
			return false;
		}
	}
	value = getBe32(&table.cache[(index - table.cacheFirst) * 4]);
	return true;
}

bool audioFilesPlayerM4aFile::getFrameSize(uint32_t index, uint32_t &size) {
	if (fixedFrameSize != 0) {
		size = fixedFrameSize;
		return true;
	}
	return (index < sizes.count) && readTable(sizes, index, size);
}

/********************************************************************
 * @brief  Ustawia framesLeft i frameOffset na początek grupy chunk
 *******************************************************************/
bool audioFilesPlayerM4aFile::findChunk(void) {
	uint32_t next;
	while ((groupIndex + 1 < groups.count) && readTable(groups, (groupIndex + 1) * 3, next) && (chunk + 1 >= next)) {
		groupIndex++;
	}
	if ((chunk >= offsets.count) || !readTable(groups, groupIndex * 3 + 1, framesLeft)) {
		return false;
	}
	uint32_t high = 0, low;
	if (isOffset64 ? (!readTable(offsets, chunk * 2, high) || !readTable(offsets, chunk * 2 + 1, low)) : !readTable(offsets, chunk, low)) {
		return false;
	}
	frameOffset = ((uint64_t) high << 32) | low;
	return true;
}

/********************************************************************
 * @brief  Ustawia następną ramkę według czasu
 *
 * @return [bool] false - błąd odczytu tabel; za końcem utworu: true, a
 * 			readFrame() zwróci 0
 *******************************************************************/
bool audioFilesPlayerM4aFile::seek(uint64_t time, uint32_t rate) {
	assert(rate > 0);
	uint64_t units = time * timeScale / rate;
	if (pFragments != nullptr) {
		return seekFragment(units);
	}
	uint32_t count, duration;
	frame = 0;
	for (uint32_t i = 0; i < times.count; i++) {
		if (!readTable(times, i * 2, count) || !readTable(times, i * 2 + 1, duration)) {
			return false;
		}
		if (units < (uint64_t) count * duration) {
			frame += (uint32_t) (units / duration);
			break;
		}
		units -= (uint64_t) count * duration;
		frame += count;
	}
	if (frame >= frameCount) {
		frame = frameCount;
		return true;
	}
	//grupa z tą ramką: całe serie grup o tej samej liczbie ramek naraz
	uint32_t skip = frame;
	chunk = 0;
	groupIndex = 0;
	while (true) {
		uint32_t first, next, perChunk;
		if (!readTable(groups, groupIndex * 3, first) || !readTable(groups, groupIndex * 3 + 1, perChunk) || (perChunk == 0)) {
			return false;
		}
		if ((groupIndex + 1 < groups.count) && readTable(groups, (groupIndex + 1) * 3, next) && (next > first) && (skip / perChunk >= next - first)) {
			skip -= (next - first) * perChunk;
			chunk += next - first;
			groupIndex++;
			continue;
		}
		chunk += skip / perChunk;
		skip %= perChunk;
		break;
	}
	if (!findChunk() || (framesLeft <= skip)) {
		return false;
	}
	framesLeft -= skip;
	for (uint32_t i = frame - skip; i < frame; i++) {
		uint32_t size;
		if (!getFrameSize(i, size)) {
			return false;
		}
		frameOffset += size;
	}
	return true;
}

/********************************************************************
 * @brief  Czyta następną ramkę
 *
 * @return [size_t] długość [B]; 0 - koniec, błąd nośnika albo ramka większa
 * 			niż bufor (uszkodzony plik)
 *******************************************************************/
size_t audioFilesPlayerM4aFile::readFrame(uint8_t *pBuffer, size_t bufferSize) {
	assert(pBuffer);
	if (frame >= frameCount) {
		return 0;
	}
	while ((framesLeft == 0) && (pFragments == nullptr)) {
		chunk++;
		if (!findChunk()) {
			frame = frameCount;
			return 0;
		}
	}
	uint32_t size;
	if (!((pFragments != nullptr) ? nextFragmentFrame(size) : getFrameSize(frame, size)) || (size > bufferSize) || (file.read(frameOffset, pBuffer, size) != size)) {
		frame = frameCount;
		return 0;
	}
	frame++;
	framesLeft--;
	frameOffset += size;
	return size;
}

/********************************************************************
 * @brief  Szuka wszystkich kawałków pliku i liczy ich ramki
 *
 * @note   Czas ramki jest w całym pliku ten sam (AAC, ALAC) - brany z pliku
 * 			raz. Ucięty plik gra do ostatniego całego kawałka.
 *******************************************************************/
bool audioFilesPlayerM4aFile::openFragments(uint64_t moov, uint64_t moovEnd) {
	static constexpr uint32_t GROW_COUNT = 64;
	uint64_t mvex, mvexEnd, data, dataEnd;
	uint8_t buffer[20];
	if (!findAtom(moov, moovEnd, atomName("mvex"), mvex, mvexEnd)) {
		return false;
	}
	while (findAtom(mvex, mvexEnd, atomName("trex"), data, dataEnd)) {
		if ((file.read(data, buffer, sizeof(buffer)) == sizeof(buffer)) && (getBe32(&buffer[4]) == trackId)) {
			frameDuration = getBe32(&buffer[12]);
			trackFrameSize = getBe32(&buffer[16]);
			break;
		}
		mvex = dataEnd;
	}
	uint64_t offset = file.getAudioStart(), next;
	uint32_t type;
	while (readAtom(offset, file.getSize(), type, data, next)) {
		if ((type == atomName("moof")) && openFragment(offset)) {
			uint64_t frames = 0;
			while (nextRun()) {
				frames += framesLeft;
			}
			if (frames > file.getSize() - frameCount) {	//ramka ma co najmniej 1 B: uszkodzony plik
				break;
			}
			if (frames > 0) {
				if (fragmentCount % GROW_COUNT == 0) {
					fragment_t *pNew = (fragment_t*) realloc(pFragments, (fragmentCount + GROW_COUNT) * sizeof(fragment_t));
					if (pNew == nullptr) {
						return false;
					}
					pFragments = pNew;
				}
				pFragments[fragmentCount].offset = offset;
				pFragments[fragmentCount].firstFrame = frameCount;
				fragmentCount++;
				frameCount += (uint32_t) frames;
			}
		}
		offset = next;
	}
	return (frameCount > 0) && (frameDuration > 0);
}

/********************************************************************
 * @brief  Ustawia się przed pierwszą serią ramek naszej ścieżki w kawałku
 *******************************************************************/
bool audioFilesPlayerM4aFile::openFragment(uint64_t offset) {
	uint64_t traf, moofEnd, data, dataEnd;
	uint32_t type;
	uint8_t buffer[32];
	framesLeft = 0;
	if (!readAtom(offset, file.getSize(), type, traf, moofEnd)) {
		return false;
	}
	while (findAtom(traf, moofEnd, atomName("traf"), nextRunOffset, trafEnd)) {
		traf = trafEnd;
		if (!findAtom(nextRunOffset, trafEnd, atomName("tfhd"), data, dataEnd) || (file.read(data, buffer, 8) != 8) || (getBe32(&buffer[4]) != trackId)) {
			continue;
		}
		const uint32_t flags = getBe32(buffer);
		(void) file.read(data + 8, buffer, 24);	//pola nieobowiązkowe; ile ich jest, mówią flagi
		size_t i = 0;
		baseOffset = offset;
		if ((flags & 0x01) != 0) {
			baseOffset = ((uint64_t) getBe32(buffer) << 32) | getBe32(&buffer[4]);
			i += 8;
		}
		i += ((flags & 0x02) != 0) ? 4 : 0;
		if ((flags & 0x08) != 0) {
			frameDuration = (frameDuration == 0) ? getBe32(&buffer[i]) : frameDuration;
			i += 4;
		}
		fixedFrameSize = ((flags & 0x10) != 0) ? getBe32(&buffer[i]) : trackFrameSize;
		frameOffset = baseOffset;
		return true;
	}
	return false;
}

/********************************************************************
 * @brief  Następna seria ramek (trun) w kawałku
 *******************************************************************/
bool audioFilesPlayerM4aFile::nextRun(void) {
	uint64_t data, dataEnd;
	uint8_t buffer[8];
	framesLeft = 0;
	if (!findAtom(nextRunOffset, trafEnd, atomName("trun"), data, dataEnd) || (file.read(data, buffer, 8) != 8)) {
		return false;
	}
	nextRunOffset = dataEnd;
	const uint32_t flags = getBe32(buffer);
	const uint32_t count = getBe32(&buffer[4]);
	data += 8;
	if ((flags & 0x01) != 0) {
		if (file.read(data, buffer, 4) != 4) {
			return false;
		}
		frameOffset = baseOffset + (int64_t) (int32_t) getBe32(buffer);
		data += 4;
	}
	data += ((flags & 0x04) != 0) ? 4 : 0;
	const uint32_t durationFields = ((flags & 0x100) != 0) ? 1 : 0;
	const bool hasSizes = (flags & 0x200) != 0;
	runFields = durationFields + (hasSizes ? 1 : 0) + (((flags & 0x400) != 0) ? 1 : 0) + (((flags & 0x800) != 0) ? 1 : 0);
	runSizeField = durationFields;
	if ((data > dataEnd) || ((uint64_t) count * runFields * 4 > dataEnd - data) || (!hasSizes && (fixedFrameSize == 0))) {
		return false;
	}
	sizes.offset = data;
	sizes.count = hasSizes ? count : 0;
	sizes.cacheCount = 0;
	if ((durationFields != 0) && (fragmentCount == 0) && (count > 0) && !readTable(sizes, (count > 1) ? runFields : 0, frameDuration)) {	//z drugiej ramki: pierwsza w pliku bywa krótsza albo dłuższa
		return false;
	}
	runFrame = 0;
	framesLeft = count;
	return true;
}

bool audioFilesPlayerM4aFile::seekFragment(uint64_t units) {
	frame = (units / frameDuration < frameCount) ? (uint32_t) (units / frameDuration) : frameCount;
	if (frame == frameCount) {
		return true;
	}
	uint32_t low = 0, high = fragmentCount;
	while (high - low > 1) {
		const uint32_t middle = low + (high - low) / 2;
		if (pFragments[middle].firstFrame <= frame) {
			low = middle;
		} else {
			high = middle;
		}
	}
	fragment = low;
	if (!openFragment(pFragments[fragment].offset)) {
		return false;
	}
	const uint32_t target = frame;
	uint32_t size;
	for (frame = pFragments[fragment].firstFrame; frame < target; frame++) {
		if (!nextFragmentFrame(size)) {
			return false;
		}
		framesLeft--;
		frameOffset += size;
	}
	return true;
}

/********************************************************************
 * @brief  Długość następnej ramki; w razie potrzeby otwiera następną serię
 * 			albo następny kawałek
 *******************************************************************/
bool audioFilesPlayerM4aFile::nextFragmentFrame(uint32_t &size) {
	while (framesLeft == 0) {
		if (nextRun()) {
			continue;
		}
		if ((fragment + 1 >= fragmentCount) || !openFragment(pFragments[++fragment].offset)) {
			return false;
		}
	}
	size = fixedFrameSize;
	const bool isGood = (sizes.count == 0) || readTable(sizes, runFrame * runFields + runSizeField, size);
	runFrame++;
	return isGood;
}
