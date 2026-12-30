/*
 * device_audioFilesPlayer_opusLibrary.c
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Kompiluje dekoder Opus z Middlewares/Third_Party/opus. Są to pliki autorów
 * bez zmian (tylko te potrzebne do dekodowania), licencja BSD (COPYING):
 * https://github.com/xiph/opus, commit
 * 02ba31e11009478dfde4a0604f2e56a8cefd7548.
 *
 * DLACZEGO TAK: katalogu biblioteki CubeIDE sam nie kompiluje (wykluczony w
 * .cproject), więc optymalizację i ustawienia biblioteki można podać tutaj.
 */

#if __has_include("../../../../../Middlewares/Third_Party/opus/include/opus.h")

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize ("O2")	//także w Debug (-O0): bez optymalizacji dekodowanie może nie nadążyć za graniem
#pragma GCC optimize ("no-strict-aliasing")
#endif

#include <stddef.h>
#include <stdint.h>

#define OPUS_BUILD
#define CELT_C							//zwykle definiują je celt.c i celt_decoder.c; tu wszystkie pliki są jednym, więc od początku
#define CELT_DECODER_C
#define FIXED_POINT 1					//liczby całkowite
#define DISABLE_FLOAT_API
#define NONTHREADSAFE_PSEUDOSTACK		//duże tablice robocze poza stosem taska; pamięć daje audioFilesPlayerDecoderOpus
#define ENABLE_HARDENING				//sprawdza dane z uszkodzonych plików
//OPUS_ARM_INLINE_ASM / _EDSP (mnożenia w asemblerze z biblioteki) NIE włączać: na radiu wolniej - 72 % zamiast 54 %
#if defined(__GNUC__) && !defined(__clang__)
#define __inline__ __inline__ __attribute__((always_inline))	//w Debug (-O0) GCC nie wstawia zwykłych inline
#endif

#include "../../../../../Middlewares/Third_Party/opus/celt/bands.c"
#include "../../../../../Middlewares/Third_Party/opus/celt/celt.c"
#include "../../../../../Middlewares/Third_Party/opus/celt/celt_decoder.c"
#include "../../../../../Middlewares/Third_Party/opus/celt/celt_lpc.c"
#include "../../../../../Middlewares/Third_Party/opus/celt/cwrs.c"
#include "../../../../../Middlewares/Third_Party/opus/celt/entcode.c"
#include "../../../../../Middlewares/Third_Party/opus/celt/entdec.c"
#include "../../../../../Middlewares/Third_Party/opus/celt/entenc.c"
#include "../../../../../Middlewares/Third_Party/opus/celt/kiss_fft.c"
#include "../../../../../Middlewares/Third_Party/opus/celt/laplace.c"
#include "../../../../../Middlewares/Third_Party/opus/celt/mathops.c"
#include "../../../../../Middlewares/Third_Party/opus/celt/mdct.c"
#include "../../../../../Middlewares/Third_Party/opus/celt/modes.c"
#include "../../../../../Middlewares/Third_Party/opus/celt/pitch.c"
#include "../../../../../Middlewares/Third_Party/opus/celt/quant_bands.c"
#include "../../../../../Middlewares/Third_Party/opus/celt/rate.c"
#include "../../../../../Middlewares/Third_Party/opus/celt/vq.c"

#include "../../../../../Middlewares/Third_Party/opus/silk/CNG.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/LPC_analysis_filter.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/LPC_fit.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/LPC_inv_pred_gain.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/NLSF2A.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/NLSF_decode.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/NLSF_stabilize.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/NLSF_unpack.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/PLC.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/bwexpander.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/bwexpander_32.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/code_signs.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/dec_API.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/decode_core.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/decode_frame.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/decode_indices.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/decode_parameters.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/decode_pitch.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/decode_pulses.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/decoder_set_fs.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/gain_quant.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/init_decoder.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/lin2log.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/log2lin.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/pitch_est_tables.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/resampler.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/resampler_down2.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/resampler_down2_3.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/resampler_private_AR2.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/resampler_private_IIR_FIR.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/resampler_private_down_FIR.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/resampler_private_up2_HQ.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/resampler_rom.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/shell_coder.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/sort.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/stereo_MS_to_LR.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/stereo_decode_pred.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/sum_sqr_shift.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/table_LSF_cos.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/tables_LTP.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/tables_NLSF_CB_NB_MB.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/tables_NLSF_CB_WB.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/tables_gain.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/tables_other.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/tables_pitch_lag.c"
#include "../../../../../Middlewares/Third_Party/opus/silk/tables_pulses_per_block.c"

#include "../../../../../Middlewares/Third_Party/opus/src/extensions.c"
#include "../../../../../Middlewares/Third_Party/opus/src/opus.c"
#include "../../../../../Middlewares/Third_Party/opus/src/opus_decoder.c"

//Pamięć robocza biblioteki (NONTHREADSAFE_PSEUDOSTACK); NULL przed zwolnieniem.
void opusLibrarySetScratch(char *pScratch) {
	scratch_ptr = pScratch;
	global_stack = pScratch;
}

//Jak opus_decode(), a z pliku wielokanałowego bierze pierwszy strumień (lewy i prawy przód).
int opusLibraryDecode(OpusDecoder *pOpus, const uint8_t *pData, int32_t size, int16_t *pPcm, int maxSamples, int isMultistream) {
	opus_int32 packetOffset = 0;
	return opus_decode_native(pOpus, pData, size, pPcm, maxSamples, 0, isMultistream, &packetOffset, 0, NULL, 0);
}

size_t opusLibraryGetScratchSize(void) {
	return GLOBAL_STACK_SIZE;
}

#endif
