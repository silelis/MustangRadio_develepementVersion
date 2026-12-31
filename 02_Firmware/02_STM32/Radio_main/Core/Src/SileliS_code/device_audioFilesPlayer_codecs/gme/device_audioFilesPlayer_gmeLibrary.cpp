/*
 * device_audioFilesPlayer_gmeLibrary.cpp
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank
 *
 * Kompiluje Game Music Emu 0.6.4 z Middlewares/Third_Party/game-music-emu:
 * NSF (NES), SPC (SNES), GBS (Game Boy), VGM (Sega). Licencja LGPL 2.1
 * (license.txt). Tylko potrzebne pliki; bez emulatora YM2612 z MAME (GPL).
 * Zmiany w plikach autorów są opisane na ich początku.
 *
 * DLACZEGO TAK: katalogu biblioteki CubeIDE sam nie kompiluje (wykluczony w
 * .cproject), więc optymalizację można włączyć tutaj.
 *
 * STAN DO PRZEWIJANIA: każdy blok pamięci biblioteki trafia na listę blocks[],
 * a gmeLibraryGetState() oddaje je dekoderowi. Plik i tablice stałe w czasie
 * grania na listę nie trafiają.
 */

#if __has_include("../../../../../Middlewares/Third_Party/game-music-emu/gme/Music_Emu.h")

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize ("O2")	//także w Debug (-O0): bez optymalizacji dekodowanie może nie nadążyć za graniem
#pragma GCC optimize ("no-strict-aliasing")
#endif

#include <algorithm>
#include <assert.h>
#include <initializer_list>
#include <limits.h>
#include <math.h>
#include <new>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderMemory.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/gme/device_audioFilesPlayer_gmeLibrary.h>

struct block_t {
	void *pMemory;
	size_t size;
};
static constexpr size_t MAX_BLOCKS = 32;							//najwięcej bierze NSF ze wszystkimi układami: ok. 15
static block_t blocks[MAX_BLOCKS];
static size_t blockCount = 0;

void gmeLibraryFree(void *pMemory) {
	for (size_t i = 0; i < blockCount; i++) {
		if (blocks[i].pMemory == pMemory) {
			blocks[i] = blocks[--blockCount];
			break;
		}
	}
	decoderMemoryFree(pMemory);
}

void *gmeLibraryRealloc(void *pMemory, size_t size) {
	if (size == 0) {
		gmeLibraryFree(pMemory);
		return nullptr;
	}
	if ((pMemory == nullptr) && (blockCount >= MAX_BLOCKS)) {
		return nullptr;
	}
	void *pNew = decoderMemoryRealloc(pMemory, size);
	if (pNew == nullptr) {
		return nullptr;
	}
	size_t i = 0;
	while ((pMemory != nullptr) && (i < blockCount) && (blocks[i].pMemory != pMemory)) {
		i++;
	}
	if (pMemory == nullptr) {
		i = blockCount++;
	}
	blocks[i] = { pNew, size };
	return pNew;
}

static void *allocBlock(size_t size) {
	return gmeLibraryRealloc(nullptr, size);
}
#define malloc allocBlock
#define realloc gmeLibraryRealloc
#define free gmeLibraryFree

#define GME_TYPES_H	//zamiast gme_types.h: tylko te formaty
#define USE_GME_GBS
#define USE_GME_NSF
#define USE_GME_SPC
#define USE_GME_VGM
#define GME_DISABLE_STEREO_DEPTH	//bez Effects_Buffer (efekty stereo, std::vector)
#define VGM_YM2612_GENS
#define BLARGG_LITTLE_ENDIAN 1
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/blargg_source.h"
#define OPLL gmeOpll	//ta sama nazwa typu jest w emu2413.h
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Ym2413_Emu.h"
#undef OPLL
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Blip_Buffer.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Classic_Emu.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Data_Reader.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Dual_Resampler.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Fir_Resampler.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Gme_File.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/M3u_Playlist.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Multi_Buffer.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Music_Emu.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Gb_Apu.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Gb_Cpu.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Gb_Oscs.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Gbs_Emu.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Nes_Apu.cpp"
//każdy emulator procesora ma własne makra o tych nazwach
#undef BRANCH
#undef CPU_READ
#undef CPU_WRITE
#undef GET_ADDR
#undef GET_SP
#undef PUSH
#undef READ
#undef READ_PROG
#undef SET_SP
#undef WRITE
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Nes_Cpu.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Nes_Fds_Apu.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Nes_Fme7_Apu.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Nes_Namco_Apu.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Nes_Oscs.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Nes_Vrc6_Apu.cpp"
#undef PI
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Nes_Vrc7_Apu.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Nsf_Emu.cpp"
#undef BRANCH
#undef CPU_READ
#undef CPU_WRITE
#undef GET_ADDR
#undef GET_SP
#undef PUSH
#undef READ
#undef READ_PROG
#undef SET_SP
#undef WRITE
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Snes_Spc.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Spc_Cpu.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Spc_Dsp.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Spc_Emu.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Spc_Filter.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Sms_Apu.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Ym2612_GENS.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Vgm_Emu.cpp"
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/Vgm_Emu_Impl.cpp"

/********************************************************************
 * YM2413 (Sega Master System FM). W tej wersji biblioteki to pusta
 * zaślepka; tu działa na emu2413, który i tak jest dla VRC7.
 *******************************************************************/
Ym2413_Emu::Ym2413_Emu() : opll(nullptr) {
}

Ym2413_Emu::~Ym2413_Emu() {
}

int Ym2413_Emu::set_rate(double sample_rate, double clock_rate) {
	if (opll != nullptr) {
		return 0;	//Vgm_Emu woła to drugi raz przy starcie utworu, z tymi samymi częstotliwościami
	}
	if (!EMU2413_createTables()) {
		return 1;
	}
	opll = reinterpret_cast<gmeOpll*>(OPLL_new((e_uint32) clock_rate, (e_uint32) sample_rate));
	return (opll == nullptr) ? 1 : 0;
}

void Ym2413_Emu::reset() {
	OPLL_reset(reinterpret_cast<OPLL*>(opll));
}

void Ym2413_Emu::write(int addr, int data) {
	OPLL_writeReg(reinterpret_cast<OPLL*>(opll), (e_uint32) addr, (e_uint32) data);
}

void Ym2413_Emu::mute_voices(int mask) {
	reinterpret_cast<OPLL*>(opll)->mask = (e_uint32) mask;
}

void Ym2413_Emu::run(int pair_count, sample_t *out) {
	for (int i = 0; i < pair_count; i++) {
		const int sample = 2 * OPLL_calc(reinterpret_cast<OPLL*>(opll));	//emu2413 gra ciszej niż YM2612
		for (int side = 0; side < out_chan_count; side++) {	//dodaje, bo w pliku mogą być dwa układy
			const int sum = *out + sample;
			*out++ = (sample_t) ((sum > INT16_MAX) ? INT16_MAX : (sum < INT16_MIN) ? INT16_MIN : sum);	//nie std::clamp(): w Debug to osobne wywołanie
		}
	}
}

/********************************************************************
 * Sterowanie
 *******************************************************************/
static constexpr uint32_t GME_SAMPLE_RATE = 44100;					//[Hz]; VGM ma czas w takich próbkach
static constexpr uint32_t MAX_SECONDS = 3600;						//[s]; uszkodzony plik może podać dowolny czas
static constexpr uint32_t FADE_MS = 5000;							//wyciszenie na końcu utworu zapętlonego
static constexpr size_t VGM_FM_FRAME = GME_SAMPLE_RATE * (1000 / 120) / 1000;	//próbki; tyle naraz robi Vgm_Emu z układem FM

static Music_Emu *pEmu;
static Multi_Buffer *pBuffer;										//nullptr = SPC, nie używa
static bool isFmFrame;
static uint64_t generatedSamples;

static uint32_t readLe32(const uint8_t *pData) {
	return (uint32_t) get_le32(pData);
}

/********************************************************************
 * @brief  Sprawdza i poprawia nagłówek VGM
 *
 * Biblioteka ufa nagłówkowi: zła wartość = czytanie poza plikiem.
 *
 * @param  [pSamples] [uint64_t*] czas utworu; 0 = nie ma go w pliku
 * @param  [pIsLooped] [bool*] utwór wraca do środka i gra dalej
 *
 * @return [bool] false - uszkodzony albo same nieobsługiwane układy
 *******************************************************************/
static bool prepareVgm(uint8_t *pFile, size_t size, uint64_t *pSamples, bool *pIsLooped) {
	static constexpr uint32_t MIN_CLOCK = 500000, MAX_CLOCK = 20000000;	//[Hz]
	static constexpr size_t PSG_CLOCK = 0x0C, YM2413_CLOCK = 0x10, GD3 = 0x14, DURATION = 0x18, LOOP = 0x1C, LOOP_DURATION = 0x20,
			YM2612_CLOCK = 0x2C, DATA = 0x34;
	if (size <= Vgm_Emu::header_size) {
		return false;
	}
	bool isChip = false;
	for (const size_t offset : { PSG_CLOCK, YM2413_CLOCK, YM2612_CLOCK }) {
		pFile[offset + 3] &= 0xCF;	//najwyższe dwa bity: dwa układy
		const uint32_t clock = readLe32(&pFile[offset]) & 0x0FFFFFFF;
		if (clock == 0) {
			pFile[offset + 3] = 0;
			continue;
		}
		if ((clock < MIN_CLOCK) || (clock > MAX_CLOCK)) {
			return false;
		}
		isChip = true;
	}
	if (!isChip || (readLe32(&pFile[DATA]) >= size - DATA)) {
		return false;
	}
	memset(&pFile[GD3], 0, 4);	//opisu utworu nie używamy
	const uint32_t loop = readLe32(&pFile[LOOP]);
	if ((loop < Vgm_Emu::header_size - LOOP) || (loop >= size - LOOP)) {
		memset(&pFile[LOOP], 0, 4);
	}
	*pIsLooped = readLe32(&pFile[LOOP]) != 0;
	*pSamples = readLe32(&pFile[DURATION]);
	if (*pIsLooped && (*pSamples > 0)) {
		*pSamples += readLe32(&pFile[LOOP_DURATION]);	//powtarzana część dwa razy
	}
	return true;
}

bool gmeLibraryOpen(uint8_t *pFile, size_t size, uint32_t defaultSeconds, gmeLibraryInfo_t *pInfo) {
	blockCount = 0;	//bloki poprzedniego utworu są już zwolnione
	pEmu = nullptr;
	pBuffer = nullptr;
	isFmFrame = false;
	generatedSamples = 0;
	pInfo->sampleRate = GME_SAMPLE_RATE;
	pInfo->samples = 0;
	int track = 0;
	bool isFade = true;												//false = utwór w pliku sam się kończy
	Classic_Emu *pClassic = nullptr;
	if (memcmp(pFile, "NESM\x1A", 5) == 0) {
		pClassic = BLARGG_NEW Nsf_Emu;
		track = pFile[7] - 1;	//domyślny utwór, od 1
	} else if (memcmp(pFile, "GBS", 3) == 0) {
		pClassic = BLARGG_NEW Gbs_Emu;
		track = pFile[5] - 1;
	} else if (memcmp(pFile, "Vgm ", 4) == 0) {
		bool isLooped;
		if (!prepareVgm(pFile, size, &pInfo->samples, &isLooped)) {
			return false;
		}
		isFade = isLooped;
		pClassic = BLARGG_NEW Vgm_Emu;
	} else {
		pEmu = BLARGG_NEW Spc_Emu;
		pInfo->sampleRate = Spc_Emu::native_sample_rate;	//bez przeliczania częstotliwości: szybciej
	}
	if (pClassic != nullptr) {
		pBuffer = BLARGG_NEW Stereo_Buffer;
		if (pBuffer == nullptr) {
			return false;
		}
		pClassic->set_buffer(pBuffer);
		pEmu = pClassic;
	}
	if ((pEmu == nullptr) || (pEmu->set_sample_rate((long) pInfo->sampleRate) != 0) || (pEmu->load_mem(pFile, (long) size) != 0)) {
		return false;
	}
	pEmu->ignore_silence(true);	//czas liczy dekoder
	pEmu->set_autoload_playback_limit(false);
	if (pEmu->type() == gme_spc_type) {
		track_info_t *pTrack = static_cast<track_info_t*>(decoderMemoryAlloc(sizeof(track_info_t)));	//4 KB, za dużo na stos
		if (pTrack == nullptr) {
			return false;
		}
		if ((pEmu->track_info(pTrack, 0) == 0) && (pTrack->length > 0)) {
			pInfo->samples = ((uint64_t) pTrack->length + FADE_MS) * pInfo->sampleRate / 1000;
		}
		decoderMemoryFree(pTrack);
	} else if (pEmu->type() == gme_vgm_type) {
		isFmFrame = (readLe32(&pFile[0x10]) != 0) || (readLe32(&pFile[0x2C]) != 0);
	} else {
		decoderMemoryFree(pFile);	//NSF i GBS mają już swoją kopię
	}
	if (pInfo->samples == 0) {
		pInfo->samples = (uint64_t) defaultSeconds * pInfo->sampleRate;
	}
	pInfo->samples = std::min<uint64_t>(pInfo->samples, (uint64_t) MAX_SECONDS * pInfo->sampleRate);
	if (pEmu->start_track(((track >= 0) && (track < pEmu->track_count())) ? track : 0) != 0) {
		return false;
	}
	const uint32_t playMs = (uint32_t) (pInfo->samples * 1000 / pInfo->sampleRate);
	if (isFade && (playMs > 2 * FADE_MS)) {
		pEmu->set_fade((long) (playMs - FADE_MS), (long) FADE_MS);
	}
	return true;
}

void gmeLibraryGenerate(int16_t *pPcm, size_t samples) {
	(void) pEmu->play((long) samples * 2, pPcm);
	generatedSamples += samples;
}

size_t gmeLibraryGetBufferedSamples(void) {
	if (isFmFrame) {
		return (VGM_FM_FRAME - (size_t) (generatedSamples % VGM_FM_FRAME)) % VGM_FM_FRAME;
	}
	return (pBuffer != nullptr) ? (size_t) pBuffer->samples_avail() / 2 : 0;
}

bool gmeLibraryGetState(size_t number, void **ppMemory, size_t *pSize) {
	if (number >= blockCount) {
		return false;
	}
	*ppMemory = blocks[number].pMemory;
	*pSize = (blocks[number].size == sizeof(Ym2612_GENS_Impl)) ? offsetof(Ym2612_GENS_Impl, g.AR_TAB) : blocks[number].size;
	return true;	//za AR_TAB: 150 KB tablic stałych w czasie grania
}

#endif
