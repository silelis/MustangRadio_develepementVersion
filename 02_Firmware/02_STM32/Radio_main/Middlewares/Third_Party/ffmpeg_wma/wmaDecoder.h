/*
 * wmaDecoder.h
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank (Mustang Radio)
 *
 * Small interface to the FFmpeg WMA Standard decoder (versions 1 and 2) in this
 * directory. This file is NOT a part of FFmpeg.
 *
 * License: GNU Lesser General Public License 2.1 or later, like the rest of
 * this directory - see COPYING.LGPLv2.1.
 */

#ifndef WMADECODER_H
#define WMADECODER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WMA_MAX_FRAME_SAMPLES 2048 /* per channel */

typedef struct wmaDecoder wmaDecoder_t;

typedef struct {
    int version;              /* 1 or 2 (format tag 0x160, 0x161) */
    int sampleRate;           /* [Hz] */
    int channels;             /* 1 or 2 */
    int byteRate;             /* [B/s], nAvgBytesPerSec */
    int blockAlign;           /* [B], nBlockAlign */
    const uint8_t *extraData; /* the rest of WAVEFORMATEX, copied */
    size_t extraDataSize;
} wmaConfig_t;

wmaDecoder_t *wmaOpen(const wmaConfig_t *pConfig); /* NULL = not supported or out of memory */
void wmaClose(wmaDecoder_t *pDecoder);
int wmaGetFrameSamples(const wmaDecoder_t *pDecoder); /* samples per channel in one frame */
int wmaUsesBitReservoir(const wmaDecoder_t *pDecoder); /* 1 = a block begins with the end of a frame from the previous block */

/* Next block of blockAlign bytes, must stay valid until wmaDecodeFrame() returns 0. Returns the number of frames, negative = bad data */
int wmaSetBlock(wmaDecoder_t *pDecoder, const uint8_t *pBlock);
/* One frame, channels interleaved. Returns samples per channel; 0 = next block needed; negative = bad data */
int wmaDecodeFrame(wmaDecoder_t *pDecoder, int16_t *pPcm);
/* Last frame, after the last block. 0 = already returned */
int wmaDecodeTail(wmaDecoder_t *pDecoder, int16_t *pPcm);
/* After a jump: the first frame decoded later is not complete (no overlap with the previous one) */
void wmaFlush(wmaDecoder_t *pDecoder);

#ifdef __cplusplus
}
#endif

#endif /* WMADECODER_H */
