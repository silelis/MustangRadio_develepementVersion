/*
 * wmaDecoder.c
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank (Mustang Radio)
 *
 * This file is NOT a part of FFmpeg, see wmaDecoder.h.
 *
 * License: GNU Lesser General Public License 2.1 or later, like the rest of
 * this directory - see COPYING.LGPLv2.1.
 */

#include "wmaDecoder.h"
#include "wma.h"

struct wmaDecoder {
    AVCodec codec;
    AVCodecContext avctx;
    WMACodecContext wma;
    uint8_t extraData[32];
};

wmaDecoder_t *wmaOpen(const wmaConfig_t *pConfig)
{
    wmaDecoder_t *p = calloc(1, sizeof(*p));
    if (!p)
        return NULL;
    const size_t extraSize = (pConfig->extraDataSize < sizeof(p->extraData)) ? pConfig->extraDataSize : sizeof(p->extraData);
    memcpy(p->extraData, pConfig->extraData, extraSize);
    p->codec.id                    = (pConfig->version == 1) ? AV_CODEC_ID_WMAV1 : AV_CODEC_ID_WMAV2;
    p->avctx.codec                 = &p->codec;
    p->avctx.priv_data             = &p->wma;
    p->avctx.extradata             = p->extraData;
    p->avctx.extradata_size        = (int) extraSize;
    p->avctx.block_align           = pConfig->blockAlign;
    p->avctx.sample_rate           = pConfig->sampleRate;
    p->avctx.bit_rate              = (int64_t) pConfig->byteRate * 8;
    p->avctx.ch_layout.nb_channels = pConfig->channels;
    if (ff_wma_decode_init(&p->avctx) < 0) {
        wmaClose(p);
        return NULL;
    }
    return p;
}

void wmaClose(wmaDecoder_t *pDecoder)
{
    if (pDecoder) {
        ff_wma_end(&pDecoder->avctx);
        free(pDecoder);
    }
}

int wmaGetFrameSamples(const wmaDecoder_t *pDecoder)
{
    return pDecoder->wma.frame_len;
}

int wmaUsesBitReservoir(const wmaDecoder_t *pDecoder)
{
    return pDecoder->wma.use_bit_reservoir != 0;
}

int wmaSetBlock(wmaDecoder_t *pDecoder, const uint8_t *pBlock)
{
    return ff_wma_superframe_start(&pDecoder->avctx, pBlock, pDecoder->avctx.block_align);
}

int wmaDecodeFrame(wmaDecoder_t *pDecoder, int16_t *pPcm)
{
    return ff_wma_superframe_next(&pDecoder->avctx, pPcm);
}

int wmaDecodeTail(wmaDecoder_t *pDecoder, int16_t *pPcm)
{
    return ff_wma_decode_tail(&pDecoder->avctx, pPcm);
}

void wmaFlush(wmaDecoder_t *pDecoder)
{
    ff_wma_flush(&pDecoder->avctx);
}
