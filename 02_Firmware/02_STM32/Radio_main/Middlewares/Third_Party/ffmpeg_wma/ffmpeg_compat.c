/*
 * ffmpeg_compat.c
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank (Mustang Radio)
 *
 * This file is NOT a part of FFmpeg, see ffmpeg_compat.h.
 *
 * License: GNU Lesser General Public License 2.1 or later, like the rest of
 * this directory - see COPYING.LGPLv2.1.
 */

#include "ffmpeg_compat.h"

/* ---------------------------------------------------------------- VLC -- */

typedef struct VLCCode {
    uint32_t code; /* aligned to the left */
    int16_t sym;
    uint8_t len;
} VLCCode;

#define VLC_MAX_TABLE_BITS 9

/*
 * Builds one table with codes which start with the given prefix, and its next
 * tables behind it. table = NULL: only counts elements.
 * Returns the number of used elements, negative value = bad code.
 */
static int vlc_build(VLCElem *table, int first, int table_bits, const VLCCode *codes, int nb_codes, uint32_t prefix, int prefix_len)
{
    const int size = 1 << table_bits;
    int used       = first + size;
    uint8_t next_bits[1 << VLC_MAX_TABLE_BITS];

    memset(next_bits, 0, sizeof(next_bits));
    for (int i = 0; i < nb_codes; i++) {
        const int len = codes[i].len - prefix_len;
        if (len <= 0 || (prefix_len > 0 && ((codes[i].code ^ prefix) >> (32 - prefix_len)) != 0))
            continue;
        const uint32_t index = (codes[i].code << prefix_len) >> (32 - table_bits);
        if (len > table_bits) {
            if (len - table_bits > next_bits[index])
                next_bits[index] = (uint8_t) (len - table_bits);
        } else if (table) {
            const int count = 1 << (table_bits - len);
            for (int j = 0; j < count; j++) {
                table[first + index + j].sym = codes[i].sym;
                table[first + index + j].len = (int16_t) len;
            }
        }
    }
    for (int i = 0; i < size; i++) {
        if (next_bits[i] == 0)
            continue;
        const int bits = (next_bits[i] < table_bits) ? next_bits[i] : table_bits;
        if (used > INT16_MAX)
            return AVERROR(EINVAL);
        if (table) {
            table[first + i].sym = (int16_t) used;
            table[first + i].len = (int16_t) -bits;
        }
        used = vlc_build(table, used, bits, codes, nb_codes, prefix | ((uint32_t) i << (32 - prefix_len - table_bits)), prefix_len + table_bits);
        if (used < 0)
            return used;
    }
    return used;
}

static int vlc_create(VLC *vlc, int nb_bits, const VLCCode *codes, int nb_codes)
{
    if (nb_bits > VLC_MAX_TABLE_BITS)
        return AVERROR(EINVAL);
    const int size = vlc_build(NULL, 0, nb_bits, codes, nb_codes, 0, 0);
    if (size < 0)
        return size;
    vlc->table = calloc((size_t) size, sizeof(VLCElem));
    if (!vlc->table)
        return AVERROR(ENOMEM);
    (void) vlc_build(vlc->table, 0, nb_bits, codes, nb_codes, 0, 0);
    return 0;
}

/* only bits: uint8_t[], codes: uint32_t[] - the WMA decoder has no other tables */
int vlc_init(VLC *vlc, int nb_bits, int nb_codes,
             const void *bits, int bits_wrap, int bits_size,
             const void *codes, int codes_wrap, int codes_size, int flags)
{
    const uint8_t *lens    = bits;
    const uint32_t *values = codes;
    (void) flags;

    if (bits_wrap != 1 || bits_size != 1 || codes_wrap != 4 || codes_size != 4)
        return AVERROR(EINVAL);
    VLCCode *list = malloc((size_t) nb_codes * sizeof(*list));
    if (!list)
        return AVERROR(ENOMEM);
    for (int i = 0; i < nb_codes; i++) {
        list[i].len  = lens[i];
        list[i].sym  = (int16_t) i;
        list[i].code = lens[i] ? values[i] << (32 - lens[i]) : 0;
    }
    const int ret = vlc_create(vlc, nb_bits, list, nb_codes);
    free(list);
    return ret;
}

/* codes follow one another; only symbols: uint8_t */
int ff_vlc_init_from_lengths(VLC *vlc, int nb_bits, int nb_codes,
                             const uint8_t *lens, int lens_wrap,
                             const void *symbols, int symbols_wrap, int symbols_size,
                             int offset, int flags, void *logctx)
{
    const uint8_t *syms = symbols;
    uint32_t code       = 0;
    (void) flags;
    (void) logctx;

    if (symbols_size != 1)
        return AVERROR(EINVAL);
    VLCCode *list = malloc((size_t) nb_codes * sizeof(*list));
    if (!list)
        return AVERROR(ENOMEM);
    for (int i = 0; i < nb_codes; i++) {
        list[i].len  = lens[i * lens_wrap];
        list[i].sym  = (int16_t) (syms[i * symbols_wrap] + offset);
        list[i].code = code;
        code        += 1u << (32 - list[i].len);
    }
    const int ret = vlc_create(vlc, nb_bits, list, nb_codes);
    free(list);
    return ret;
}

void ff_vlc_free(VLC *vlc)
{
    av_freep(&vlc->table);
}

/* --------------------------------------------------------------- MDCT -- */

typedef struct Complex {
    float re;
    float im;
} Complex;

struct AVTXContext {
    int len;        /* number of coefficients, power of 2 */
    float scale;
    Complex *fft;   /* exp(-2 * pi * i * k / n), n = len / 2, k < 3 / 4 * n */
    Complex *twist; /* exp(-pi * i * (8 * k + 1) / (8 * len)), k < n */
    Complex *work;  /* 2 * n */
};

COMPAT_INLINE Complex complex_mul(Complex a, Complex b)
{
    const Complex r = { a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re };
    return r;
}

/* Stockham FFT, radix 4 and one radix 2 pass if needed; returns x or y - where the result is */
static Complex *fft_calc(const AVTXContext *s, Complex *x, Complex *y)
{
    int n      = s->len / 2;
    int stride = 1;

    while (n >= 4) {
        const int m = n / 4;
        for (int p = 0; p < m; p++) {
            const Complex w1  = s->fft[p * stride];
            const Complex w2  = s->fft[2 * p * stride];
            const Complex w3  = s->fft[3 * p * stride];
            const Complex *in = &x[stride * p];
            Complex *out      = &y[stride * 4 * p];
            for (int q = 0; q < stride; q++) {
                const Complex a = in[q];
                const Complex b = in[q + stride * m];
                const Complex c = in[q + stride * 2 * m];
                const Complex d = in[q + stride * 3 * m];
                const Complex apc  = { a.re + c.re, a.im + c.im };
                const Complex amc  = { a.re - c.re, a.im - c.im };
                const Complex bpd  = { b.re + d.re, b.im + d.im };
                const Complex jbmd = { d.im - b.im, b.re - d.re }; /* i * (b - d) */
                const Complex y1 = { amc.re - jbmd.re, amc.im - jbmd.im };
                const Complex y2 = { apc.re - bpd.re, apc.im - bpd.im };
                const Complex y3 = { amc.re + jbmd.re, amc.im + jbmd.im };
                out[q].re = apc.re + bpd.re;
                out[q].im = apc.im + bpd.im;
                out[q + stride]     = complex_mul(y1, w1);
                out[q + stride * 2] = complex_mul(y2, w2);
                out[q + stride * 3] = complex_mul(y3, w3);
            }
        }
        Complex *t = x;
        x = y;
        y = t;
        n      /= 4;
        stride *= 4;
    }
    if (n == 2) {
        for (int q = 0; q < stride; q++) {
            const Complex a = x[q];
            const Complex b = x[q + stride];
            y[q].re = a.re + b.re;
            y[q].im = a.im + b.im;
            y[q + stride].re = a.re - b.re;
            y[q + stride].im = a.im - b.im;
        }
        x = y;
    }
    return x;
}

/*
 * out[n] = -scale * sum(in[k] * cos(pi / len * (n + 1 / 2 + len / 2) * (k + 1 / 2))), n < 2 * len (sign as in FFmpeg)
 * DCT-IV from a complex FFT of len / 2 points, the rest of the output is its mirror image.
 */
static void imdct_full(AVTXContext *s, void *output, void *input, ptrdiff_t stride)
{
    const int len   = s->len;
    const int half  = len / 2;
    const float *in = input;
    float *out      = output;
    (void) stride;

    for (int k = 0; k < half; k++) {
        const Complex t = { in[2 * k] * s->scale, in[len - 1 - 2 * k] * s->scale };
        s->work[k] = complex_mul(t, s->twist[k]);
    }
    const Complex *t = fft_calc(s, s->work, s->work + half);
    for (int k = 0; k < half; k++) {
        const Complex u  = complex_mul(t[k], s->twist[k]);
        const int even   = 2 * k;           /* u.re = dct4[even] */
        const int odd    = len - 1 - 2 * k; /* -u.im = dct4[odd] */
        const float vals[2] = { u.re, -u.im };
        const int pos[2]    = { even, odd };
        for (int i = 0; i < 2; i++) {
            const int m = pos[i];
            if (m >= half) {
                out[m - half]             = -vals[i];
                out[len + half - 1 - m]   = vals[i];
            } else {
                out[len + half - 1 - m]   = vals[i];
                out[len + half + m]       = vals[i];
            }
        }
    }
}

int av_tx_init(AVTXContext **ctx, av_tx_fn *tx, enum AVTXType type, int inv, int len, const void *scale, uint64_t flags)
{
    const int half = len / 2;
    (void) type;
    (void) inv;
    (void) flags;

    AVTXContext *s = calloc(1, sizeof(*s));
    if (!s)
        return AVERROR(ENOMEM);
    s->len   = len;
    s->scale = *(const float *) scale;
    s->fft   = malloc((size_t) half * sizeof(Complex));
    s->twist = malloc((size_t) half * sizeof(Complex));
    s->work  = malloc((size_t) len * sizeof(Complex));
    if (!s->fft || !s->twist || !s->work) {
        av_tx_uninit(&s);
        return AVERROR(ENOMEM);
    }
    for (int k = 0; k < half; k++) {
        s->fft[k].re   = (float) cos(2 * M_PI * k / half);
        s->fft[k].im   = (float) -sin(2 * M_PI * k / half);
        s->twist[k].re = (float) cos(M_PI * (8 * k + 1) / (8.0 * len));
        s->twist[k].im = (float) -sin(M_PI * (8 * k + 1) / (8.0 * len));
    }
    *ctx = s;
    *tx  = imdct_full;
    return 0;
}

void av_tx_uninit(AVTXContext **ctx)
{
    AVTXContext *s = *ctx;
    if (!s)
        return;
    free(s->fft);
    free(s->twist);
    free(s->work);
    free(s);
    *ctx = NULL;
}

/* ------------------------------------------------- vector operations -- */

static void vector_fmul_add(float *dst, const float *src0, const float *src1, const float *src2, int len)
{
    for (int i = 0; i < len; i++)
        dst[i] = src0[i] * src1[i] + src2[i];
}

static void vector_fmul_reverse(float *dst, const float *src0, const float *src1, int len)
{
    src1 += len - 1;
    for (int i = 0; i < len; i++)
        dst[i] = src0[i] * src1[-i];
}

static void butterflies_float(float *v1, float *v2, int len)
{
    for (int i = 0; i < len; i++) {
        const float t = v1[i] - v2[i];
        v1[i] += v2[i];
        v2[i]  = t;
    }
}

AVFloatDSPContext *avpriv_float_dsp_alloc(int bit_exact)
{
    AVFloatDSPContext *dsp = malloc(sizeof(*dsp));
    (void) bit_exact;
    if (dsp) {
        dsp->vector_fmul_add     = vector_fmul_add;
        dsp->vector_fmul_reverse = vector_fmul_reverse;
        dsp->butterflies_float   = butterflies_float;
    }
    return dsp;
}
