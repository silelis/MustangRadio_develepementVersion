/*
 * apeDecoder.h
 *
 * Small Monkey's Audio (APE) decoder for microcontrollers, written in C for the
 * Mustang Radio project (2026-12-30). It is derived from the Monkey's Audio
 * SDK 13.74, Copyright 2000-2027 Matthew T. Ashland, 3-clause BSD license - see
 * License.txt. It is not the original SDK: only decoding of files made by
 * version 3.95 and later is supported.
 */
#ifndef APE_DECODER_H_
#define APE_DECODER_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct apeDecoder apeDecoder_t;

/* Reads from any place of the file; returns the number of bytes read. */
typedef size_t (*apeRead_t)(void *context, uint64_t offset, void *buffer, size_t size);

typedef struct {
	uint32_t sampleRate;
	uint32_t channels;		/* 1 or 2 */
	uint32_t bitsPerSample;		/* 8, 16 or 24 */
	uint32_t compressionLevel;	/* 1000 (fast) - 5000 (insane) */
	uint32_t blocksPerFrame;	/* samples per channel in one frame */
	uint32_t totalFrames;
	uint64_t totalBlocks;		/* samples per channel in the file */
} apeInfo_t;

/* NULL: not an APE file, not supported or not enough memory. */
apeDecoder_t *apeOpen(apeRead_t read, void *context, uint64_t fileSize, apeInfo_t *info);
void apeClose(apeDecoder_t *ape);

/* Decoding always starts at the beginning of a frame. Returns 0 on success. */
int apeStartFrame(apeDecoder_t *ape, uint32_t frame);

/* Decodes up to maxBlocks samples per channel of the current frame (16 bits,
 * channels interleaved). Returns the number of samples; 0 = end of the frame,
 * -1 = the frame is damaged, start the next one. */
int apeDecode(apeDecoder_t *ape, int16_t *output, int maxBlocks);

/* Saved state of the decoder (between two apeDecode() calls): a way back without
 * decoding from the beginning of the frame. Only for the same decoder object. */
size_t apeGetStateSize(const apeDecoder_t *ape);
void apeSaveState(const apeDecoder_t *ape, void *state);
void apeLoadState(apeDecoder_t *ape, const void *state);

#ifdef __cplusplus
}
#endif
#endif /* APE_DECODER_H_ */
