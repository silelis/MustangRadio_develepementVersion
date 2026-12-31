/*
 * ffmpeg_compat.h
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank (Mustang Radio)
 *
 * This file is NOT a part of FFmpeg. It replaces the small part of FFmpeg
 * (libavutil / libavcodec: bit reader, VLC tables, MDCT, memory) which the WMA
 * decoder in this directory needs. Written from scratch, names and parameters
 * as in FFmpeg n7.1, so the decoder files stay almost unchanged.
 *
 * License: GNU Lesser General Public License 2.1 or later, like the rest of
 * this directory - see COPYING.LGPLv2.1.
 */

#ifndef FFMPEG_COMPAT_H
#define FFMPEG_COMPAT_H

#include <errno.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* attributes and logs */
#define av_cold
#define av_warn_unused_result
#define DECLARE_ALIGNED(n, t, v) t v
#define FF_ARRAY_ELEMS(a) (sizeof(a) / sizeof((a)[0]))
#define av_log(...) do { } while (0)
#define ff_dlog(...) do { } while (0)
#define ff_tlog(...) do { } while (0)
#if defined(__GNUC__) && !defined(__clang__)
#define COMPAT_INLINE static inline __attribute__((always_inline)) /* also in Debug (-O0) */
#else
#define COMPAT_INLINE static inline
#endif

#define AVERROR(e) (-(e))
#define AVERROR_INVALIDDATA (-1000)
#define AVERROR_PATCHWELCOME (-1001)
#define AV_INPUT_BUFFER_PADDING_SIZE 64
#define AV_CODEC_FLAG_BITEXACT 0
#define MIN_CACHE_BITS 25

/* memory */
#define av_malloc_array(n, size) malloc((size_t) (n) * (size))
COMPAT_INLINE void av_freep(void *arg)
{
    void *p;
    memcpy(&p, arg, sizeof(p));
    free(p);
    memset(arg, 0, sizeof(p));
}

COMPAT_INLINE unsigned AV_RL16(const uint8_t *p)
{
    return p[0] | (p[1] << 8);
}

COMPAT_INLINE int av_log2(unsigned v)
{
    int n = 0;
    while (v >>= 1)
        n++;
    return n;
}

COMPAT_INLINE double ff_exp10(double x)
{
    return exp2(3.32192809488736234787 * x);
}

COMPAT_INLINE int16_t float_to_int16(float x)
{
    x *= 32768.0f;
    if (!(x > -32768.0f)) /* also NaN */
        return -32768;
    if (x >= 32767.0f)
        return 32767;
    return (int16_t) lrintf(x);
}

/* codec description: only the fields used by the WMA decoder */
enum AVCodecID {
    AV_CODEC_ID_WMAV1 = 1,
    AV_CODEC_ID_WMAV2,
};

typedef struct AVCodec {
    enum AVCodecID id;
} AVCodec;

typedef struct AVChannelLayout {
    int nb_channels;
} AVChannelLayout;

typedef struct AVCodecContext {
    const AVCodec *codec;
    void *priv_data;
    uint8_t *extradata;
    int extradata_size;
    int block_align;
    int sample_rate;
    int64_t bit_rate;
    int flags;
    AVChannelLayout ch_layout;
} AVCodecContext;

/* bit reader: never reads outside the buffer, missing bits are zeros */
typedef struct GetBitContext {
    const uint8_t *buffer;
    int index;
    int size_in_bits;
} GetBitContext;

COMPAT_INLINE void init_get_bits(GetBitContext *s, const uint8_t *buffer, int bit_size)
{
    s->buffer       = buffer;
    s->index        = 0;
    s->size_in_bits = bit_size;
}

COMPAT_INLINE int get_bits_count(const GetBitContext *s)
{
    return s->index;
}

COMPAT_INLINE int get_bits_left(const GetBitContext *s)
{
    return s->size_in_bits - s->index;
}

COMPAT_INLINE void skip_bits(GetBitContext *s, int n)
{
    s->index += n;
    if (s->index > s->size_in_bits + 8)
        s->index = s->size_in_bits + 8;
}

/* n: 1 to 25 */
COMPAT_INLINE unsigned show_bits(const GetBitContext *s, int n)
{
    const int first = s->index >> 3;
    const int size  = (s->size_in_bits + 7) >> 3;
    uint32_t cache;

    if (first + 4 <= size) {
        memcpy(&cache, s->buffer + first, 4);
        cache = __builtin_bswap32(cache);
    } else {
        cache = 0;
        for (int i = 0; i < 4; i++)
            cache = (cache << 8) | ((first + i < size) ? s->buffer[first + i] : 0);
    }
    return (cache << (s->index & 7)) >> (32 - n);
}

COMPAT_INLINE unsigned get_bits(GetBitContext *s, int n)
{
    const unsigned v = show_bits(s, n);
    skip_bits(s, n);
    return v;
}

COMPAT_INLINE unsigned get_bits1(GetBitContext *s)
{
    return get_bits(s, 1);
}

COMPAT_INLINE unsigned get_bits_long(GetBitContext *s, int n)
{
    if (n <= MIN_CACHE_BITS)
        return get_bits(s, n);
    const unsigned high = get_bits(s, 16);
    return (high << (n - 16)) | get_bits(s, n - 16);
}

COMPAT_INLINE void align_get_bits(GetBitContext *s)
{
    skip_bits(s, -s->index & 7);
}

/* variable length codes */
typedef struct VLCElem {
    int16_t sym; /* symbol or the first element of the next table */
    int16_t len; /* code length; negative = bits of the next table; 0 = no such code */
} VLCElem;

typedef struct VLC {
    VLCElem *table;
} VLC;

int vlc_init(VLC *vlc, int nb_bits, int nb_codes,
             const void *bits, int bits_wrap, int bits_size,
             const void *codes, int codes_wrap, int codes_size, int flags);
int ff_vlc_init_from_lengths(VLC *vlc, int nb_bits, int nb_codes,
                             const uint8_t *lens, int lens_wrap,
                             const void *symbols, int symbols_wrap, int symbols_size,
                             int offset, int flags, void *logctx);
void ff_vlc_free(VLC *vlc);

COMPAT_INLINE int get_vlc2(GetBitContext *s, const VLCElem *table, int bits, int max_depth)
{
    const VLCElem *e = &table[show_bits(s, bits)];

    while (e->len < 0 && --max_depth > 0) {
        skip_bits(s, bits);
        bits = -e->len;
        e    = &table[e->sym + show_bits(s, bits)];
    }
    if (e->len <= 0)
        return -1;
    skip_bits(s, e->len);
    return e->sym;
}

/* inverse MDCT: len coefficients in, 2 * len samples out */
typedef struct AVTXContext AVTXContext;
typedef void (*av_tx_fn)(AVTXContext *s, void *out, void *in, ptrdiff_t stride);
enum AVTXType {
    AV_TX_FLOAT_MDCT = 1,
};
#define AV_TX_FULL_IMDCT 1

int av_tx_init(AVTXContext **ctx, av_tx_fn *tx, enum AVTXType type, int inv, int len, const void *scale, uint64_t flags);
void av_tx_uninit(AVTXContext **ctx);

/* vector operations */
typedef struct AVFloatDSPContext {
    void (*vector_fmul_add)(float *dst, const float *src0, const float *src1, const float *src2, int len);
    void (*vector_fmul_reverse)(float *dst, const float *src0, const float *src1, int len);
    void (*butterflies_float)(float *v1, float *v2, int len);
} AVFloatDSPContext;

AVFloatDSPContext *avpriv_float_dsp_alloc(int bit_exact);

#endif /* FFMPEG_COMPAT_H */
