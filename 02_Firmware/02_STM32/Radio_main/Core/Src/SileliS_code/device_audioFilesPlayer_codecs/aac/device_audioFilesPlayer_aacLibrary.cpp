/*
 * device_audioFilesPlayer_aacLibrary.cpp
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Kompiluje dekoder AAC LC / HE-AAC / HE-AAC v2 firmy PacketVideo z katalogu
 * Middlewares/Third_Party/pvaac. Pliki autorów bez zmian oprócz trzech, zabezpieczonych przed
 * uszkodzonymi danymi (get_tns.cpp, extractframeinfo.cpp, sbr_reset_dec.cpp - opis
 * zmiany na początku każdego). Licencja Apache 2.0 (NOTICE), w
 * części plików dodatkowo nota ISO/MPEG w nagłówku. Źródło: Android 4.0,
 * https://android.googlesource.com/platform/frameworks/base, commit
 * df331873c8576e0ae34ae1ee3cc258beed373535, media/libstagefright/codecs/aacdec
 * (bez SoftAAC.cpp i SoftAAC.h - to część Androida, nie dekodera).
 *
 * DLACZEGO TAK: katalogów tych bibliotek CubeIDE sam nie kompiluje (wykluczone w .cproject), więc
 * optymalizację można włączyć tutaj - bez zmian w bibliotece i w projekcie.
 *
 * #define / #undef MIĘDZY PLIKAMI: biblioteka używa tych samych nazw makr z
 * różnymi wartościami w różnych plikach. Każdy plik dostaje dokładnie te, które
 * miałby kompilowany osobno. Nie zmieniać kolejności ani wartości.
 */

#if __has_include("../../../../../Middlewares/Third_Party/pvaac/pvmp4audiodecoder_api.h")

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize ("O2", "no-strict-aliasing")	//także w Debug (-O0): bez optymalizacji dekodowanie może nie nadążyć za graniem
#pragma GCC diagnostic ignored "-Wnarrowing"	//tablice biblioteki sprzed C++11
#endif

#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>

#if defined(__GNUC__) && !defined(__clang__)
#define inline inline __attribute__((always_inline))	//w Debug (-O0) GCC nie wstawia zwykłych inline - mnożenia byłyby osobnymi funkcjami
#endif
#define AAC_PLUS 1
#define HQ_SBR 1
#define PARAMETRICSTEREO 1
#define OSCL_IMPORT_REF
#define OSCL_EXPORT_REF
#define OSCL_UNUSED_ARG(x)

#define exp_rotation_N_256 exp_rotation_N_256_mdct
#define exp_rotation_N_2048 exp_rotation_N_2048_mdct
#include "../../../../../Middlewares/Third_Party/pvaac/mdct_fxp.h"
#undef exp_rotation_N_256
#undef exp_rotation_N_2048
#include "../../../../../Middlewares/Third_Party/pvaac/imdct_fxp.h"
#include "../../../../../Middlewares/Third_Party/pvaac/analysis_sub_band.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/apply_ms_synt.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/apply_tns.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/buf_getbits.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/byte_align.cpp"
#undef BYTE_ALIGN_MASK
#undef BYTE_ALIGN_ROUNDUP
#include "../../../../../Middlewares/Third_Party/pvaac/calc_auto_corr.cpp"
#undef N
#include "../../../../../Middlewares/Third_Party/pvaac/calc_gsfb_table.cpp"
#define Qfmt(x) (Int16)(x*(((Int32)1<<15)*1.11111111111111111F) + (x>=0?0.5F:-0.5F))
#include "../../../../../Middlewares/Third_Party/pvaac/calc_sbr_anafilterbank.cpp"
#undef Qfmt
#include "../../../../../Middlewares/Third_Party/pvaac/calc_sbr_envelope.cpp"
#undef Q30fmt
#undef Q28fmt
#undef Q15fmt
#undef Qfmt15
#define N 14
#define Qfmt(x) (Int16)(x*(((Int32)1<<15)*1.11111111111111111F) + (x>=0?0.5F:-0.5F))
#include "../../../../../Middlewares/Third_Party/pvaac/calc_sbr_synfilterbank.cpp"
#undef saturate2
#undef N
#undef Qfmt
#include "../../../../../Middlewares/Third_Party/pvaac/check_crc.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/dct16.cpp"
#undef Qfmt_31
#undef Qfmt15
#include "../../../../../Middlewares/Third_Party/pvaac/dct64.cpp"
#undef Qfmt31
#undef Qfmt
#include "../../../../../Middlewares/Third_Party/pvaac/decode_huff_cw_binary.cpp"
#undef MAX_CW_LEN
#undef MASK_IDX
#undef MASK_RIGHT
#undef UPPER16
#undef MASK_LOW16
#include "../../../../../Middlewares/Third_Party/pvaac/decode_noise_floorlevels.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/deinterleave.cpp"
#define ALL_ZEROS_BUFFER 31
#include "../../../../../Middlewares/Third_Party/pvaac/digit_reversal_tables.cpp"
#undef ALL_ZEROS_BUFFER
#include "../../../../../Middlewares/Third_Party/pvaac/dst16.cpp"
#undef Qfmt
#undef R_SHIFT
#include "../../../../../Middlewares/Third_Party/pvaac/dst32.cpp"
#undef Qfmt31
#undef R_SHIFT1
#undef Qfmt29
#include "../../../../../Middlewares/Third_Party/pvaac/dst8.cpp"
#undef Qfmt31
#undef Qfmt
#undef Qfmt15
#undef R_SHIFT
#include "../../../../../Middlewares/Third_Party/pvaac/esc_iquant_scaling.cpp"
#undef UPPER16
#undef MASK_LOW16
#undef ORDER
#undef FACTOR
#undef INPUTRANGE
#undef SPACING
#undef TABLESIZE
#undef QTABLE
#undef SIGNED32BITS
#undef ROUND_UP
#undef pv_abs
#include "../../../../../Middlewares/Third_Party/pvaac/extractframeinfo.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/fft_rx4_long.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/fft_rx4_short.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/fft_rx4_tables_fxp.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/find_adts_syncword.cpp"
#undef FIND_ADTS_ERROR
#define ALL_ZEROS_BUFFER 31
#include "../../../../../Middlewares/Third_Party/pvaac/fwd_long_complex_rot.cpp"
#undef ALL_ZEROS_BUFFER
#define ALL_ZEROS_BUFFER 31
#include "../../../../../Middlewares/Third_Party/pvaac/fwd_short_complex_rot.cpp"
#undef ALL_ZEROS_BUFFER
#include "../../../../../Middlewares/Third_Party/pvaac/gen_rand_vector.cpp"
#undef SQRT_OF_2
#undef INV_SQRT_OF_2
#undef INV_SQRT_POLY_ORDER
#include "../../../../../Middlewares/Third_Party/pvaac/get_adif_header.cpp"
#undef ADIF_ID
#include "../../../../../Middlewares/Third_Party/pvaac/get_adts_header.cpp"
#undef LENGTH_VARIABLE_HEADER
#undef LENGTH_FIXED_HEADER
#undef LENGTH_SYNCWORD
#undef LENGTH_CRC
#undef ID_BIT_FILTER
#undef SYNCWORD_15BITS
#undef MASK_28BITS
#include "../../../../../Middlewares/Third_Party/pvaac/get_audio_specific_config.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/get_dse.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/get_ele_list.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/get_ga_specific_config.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/get_ics_info.cpp"
#undef LEN_PREDICTOR_DATA_PRESENT
#include "../../../../../Middlewares/Third_Party/pvaac/get_prog_config.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/get_pulse_data.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/get_sbr_bitstream.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/get_sbr_startfreq.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/get_sbr_stopfreq.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/get_tns.cpp"
#undef SCALE_FACTOR_BAND_OFFSET
#undef MINIMUM
#include "../../../../../Middlewares/Third_Party/pvaac/getfill.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/getgroup.cpp"
#undef SEVEN
#include "../../../../../Middlewares/Third_Party/pvaac/getics.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/getmask.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/hcbtables_binary.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/huffcb.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/huffdecode.cpp"
#undef LEFT
#undef RIGHT
#include "../../../../../Middlewares/Third_Party/pvaac/hufffac.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/huffspec_fxp.cpp"
#undef ORDER
#undef QTABLE
#undef SIGNED32BITS
#undef ROUND_UP
#include "../../../../../Middlewares/Third_Party/pvaac/idct16.cpp"
#undef Qfmt31
#undef Qfmt
#undef R_SHIFT
#include "../../../../../Middlewares/Third_Party/pvaac/idct32.cpp"
#undef R_SHIFT1
#undef Qfmt1
#undef Qfmt3
#include "../../../../../Middlewares/Third_Party/pvaac/idct8.cpp"
#undef Qfmt
#undef Qfmt15
#undef R_SHIFT
#define ALL_ZEROS_BUFFER 31
#include "../../../../../Middlewares/Third_Party/pvaac/imdct_fxp.cpp"
#undef ERROR_IN_FRAME_SIZE
#undef ALL_ZEROS_BUFFER
#include "../../../../../Middlewares/Third_Party/pvaac/infoinit.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/init_sbr_dec.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/intensity_right.cpp"
#define ALL_ZEROS_BUFFER 31
#include "../../../../../Middlewares/Third_Party/pvaac/inv_long_complex_rot.cpp"
#undef ALL_ZEROS_BUFFER
#define ALL_ZEROS_BUFFER 31
#include "../../../../../Middlewares/Third_Party/pvaac/inv_short_complex_rot.cpp"
#undef ALL_ZEROS_BUFFER
#include "../../../../../Middlewares/Third_Party/pvaac/iquant_table.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/long_term_prediction.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/long_term_synthesis.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/lt_decode.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/mdct_fxp.cpp"
#undef ERROR_IN_FRAME_SIZE
#include "../../../../../Middlewares/Third_Party/pvaac/mdst.cpp"
#undef Qfmt1
#undef Qfmt
#include "../../../../../Middlewares/Third_Party/pvaac/mix_radix_fft.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/ms_synt.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/pns_corr.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/pns_intensity_right.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/pns_left.cpp"
#define Qfmt15(x) (Int16)(x*((Int32)1<<15) + (x>=0?0.5F:-0.5F))
#define R_SHIFT 29
#include "../../../../../Middlewares/Third_Party/pvaac/ps_all_pass_filter_coeff.cpp"
#undef Qfmt15
#undef R_SHIFT
#define Qfmt15(x) (Int16)(x*((Int32)1<<15) + (x>=0?0.5F:-0.5F))
#define R_SHIFT 29
#include "../../../../../Middlewares/Third_Party/pvaac/ps_all_pass_fract_delay_filter.cpp"
#undef Qfmt15
#undef R_SHIFT
#include "../../../../../Middlewares/Third_Party/pvaac/ps_allocate_decoder.cpp"
#undef Q30_fmt
#undef R_SHIFT
#include "../../../../../Middlewares/Third_Party/pvaac/ps_applied.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/ps_bstr_decoding.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/ps_channel_filtering.cpp"
#undef Qfmt31
#undef R_SHIFT
#include "../../../../../Middlewares/Third_Party/pvaac/ps_decode_bs_utils.cpp"
#define Qfmt15(x) (Int16)(x*((Int32)1<<15) + (x>=0?0.5F:-0.5F))
#define R_SHIFT 29
#include "../../../../../Middlewares/Third_Party/pvaac/ps_decorrelate.cpp"
#undef Qfmt15
#undef R_SHIFT
#include "../../../../../Middlewares/Third_Party/pvaac/ps_fft_rx8.cpp"
#undef R_SHIFT
#include "../../../../../Middlewares/Third_Party/pvaac/ps_hybrid_analysis.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/ps_hybrid_filter_bank_allocation.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/ps_hybrid_synthesis.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/ps_init_stereo_mixing.cpp"
#undef Q30_fmt
#undef R_SHIFT
#include "../../../../../Middlewares/Third_Party/pvaac/ps_pwr_transient_detection.cpp"
#undef Qfmt31
#undef R_SHIFT
#include "../../../../../Middlewares/Third_Party/pvaac/ps_read_data.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/ps_stereo_processing.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/pulse_nc.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/pv_div.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/pv_log2.cpp"
#undef Q_fmt
#undef R_SHIFT
#include "../../../../../Middlewares/Third_Party/pvaac/pv_normalize.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/pv_pow2.cpp"
#undef Q_fmt
#undef POW_2_TABLE_LENGTH
#undef POW_2_TABLE_LENGTH_m_2
#undef Q27fmt
#undef R_SHIFT
#include "../../../../../Middlewares/Third_Party/pvaac/pv_sine.cpp"
#undef Q_fmt
#undef R_SHIFT
#include "../../../../../Middlewares/Third_Party/pvaac/pv_sqrt.cpp"
#undef Q_fmt
#undef R_SHIFT
#include "../../../../../Middlewares/Third_Party/pvaac/pvmp4audiodecoderconfig.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/pvmp4audiodecoderframe.cpp"
#undef LEFT
#undef RIGHT
#include "../../../../../Middlewares/Third_Party/pvaac/pvmp4audiodecodergetmemrequirements.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/pvmp4audiodecoderinitlibrary.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/pvmp4audiodecoderresetbuffer.cpp"
#undef LEFT
#undef RIGHT
#include "../../../../../Middlewares/Third_Party/pvaac/pvmp4setaudioconfig.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/q_normalize.cpp"
#define Qfmt(x) (Int16)(x*(((Int32)1<<15)*1.11111111111111111F) + (x>=0?0.5F:-0.5F))
#include "../../../../../Middlewares/Third_Party/pvaac/qmf_filterbank_coeff.cpp"
#undef Qfmt
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_aliasing_reduction.cpp"
#undef Q30fmt
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_applied.cpp"
#undef LEFT
#undef RIGHT
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_code_book_envlevel.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_crc_check.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_create_limiter_bands.cpp"
#undef Q_fmt
#undef R_SHIFT
#define N 14
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_dec.cpp"
#undef N
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_decode_envelope.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_decode_huff_cw.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_downsample_lo_res.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_envelope_calc_tbl.cpp"
#undef Q30_fmt
#undef Qfmt15
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_envelope_unmapping.cpp"
#undef Qfmt
#undef R_SHIFT
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_extract_extended_data.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_find_start_andstop_band.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_generate_high_freq.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_get_additional_data.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_get_cpe.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_get_dir_control_data.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_get_envelope.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_get_header_data.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_get_noise_floor_data.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_get_sce.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_inv_filt_levelemphasis.cpp"
#undef Qfmt
#undef R_SHIFT
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_open.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_read_data.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_requantize_envelope_data.cpp"
#undef Qfmt
#undef R_SHIFT
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_reset_dec.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/sbr_update_freq_scale.cpp"
#undef Q28fmt
#undef Q_fmt
#undef R_SHIFT
#include "../../../../../Middlewares/Third_Party/pvaac/set_mc_info.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/sfb.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/shellsort.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/synthesis_sub_band.cpp"
#undef Qfmt_30
#undef Qfmt_25
#undef SCALE_DOWN_LP
#undef SCALE_DOWN_HQ
#include "../../../../../Middlewares/Third_Party/pvaac/tns_ar_filter.cpp"
#undef UPPER16
#undef MASK_LOW16
#include "../../../../../Middlewares/Third_Party/pvaac/tns_decode_coef.cpp"
#undef UPPER16
#undef MASK_LOW16
#include "../../../../../Middlewares/Third_Party/pvaac/tns_inv_filter.cpp"
#define ALL_ZEROS_BUFFER 31
#include "../../../../../Middlewares/Third_Party/pvaac/trans4m_freq_2_time_fxp.cpp"
#undef ROUNDING_SCALED
#undef limiter
#undef ALL_ZEROS_BUFFER
#include "../../../../../Middlewares/Third_Party/pvaac/trans4m_time_2_freq_fxp.cpp"
#include "../../../../../Middlewares/Third_Party/pvaac/unpack_idx.cpp"
#undef pv_abs
#undef DIV_3_CUBED
#undef THREE_CUBED
#undef DIV_3_SQUARED
#undef THREE_SQUARED
#undef Q_FORMAT_MOD
#undef Q_FORMAT_MOD2
#undef Q_FORMAT_MOD3
#undef LOWER_5_BITS_MASK
#include "../../../../../Middlewares/Third_Party/pvaac/window_tables_fxp.cpp"

#endif
