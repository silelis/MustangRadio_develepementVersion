/*
 * apeDecoder.c
 *
 * Small Monkey's Audio (APE) decoder for microcontrollers, written in C for the
 * Mustang Radio project (2026-12-30). It is derived from the Monkey's Audio
 * SDK 13.74, Copyright 2000-2027 Matthew T. Ashland, 3-clause BSD license - see
 * License.txt. Based on: APEHeader.cpp, APEDecompressCore.cpp, UnBitArray.cpp,
 * Old/UnBitArrayOld.cpp, NewPredictor.cpp, NNFilter*.cpp, Prepare.cpp.
 *
 * Differences from the SDK: no exceptions, threads or tables of 64 KB, damaged
 * data is reported by a flag, the seek table is read from the file when needed,
 * checksums of frames are not verified (a checksum is known only after the whole
 * frame was played), samples outside the range of the file mean damaged data,
 * output is always 16 bits.
 */
#include "apeDecoder.h"

#include <stdlib.h>
#include <string.h>

#if defined(__ARM_FEATURE_DSP) && defined(__arm__)
#include <arm_acle.h>
#define APE_USE_DSP	1
#endif

/* Some projects compile with -O0 and switch the optimization on only for this file
 * (#pragma GCC optimize); GCC then ignores a plain "inline". */
#if defined(__GNUC__)
#define APE_INLINE	static inline __attribute__((always_inline))
#else
#define APE_INLINE	static inline
#endif

#define APE_INPUT_SIZE		4096	/* bytes, multiple of 4 */
#define APE_WINDOW		512
#define APE_MAX_FILTERS		3
#define APE_BOTTOM		0x00800000u

#define FLAG_8_BIT		1
#define FLAG_PEAK_LEVEL		4
#define FLAG_24_BIT		8
#define FLAG_SEEK_ELEMENTS	16
#define FLAG_CREATE_WAV_HEADER	32
#define FLAG_FLOATING_POINT	4096

#define SPECIAL_LEFT_SILENCE	1
#define SPECIAL_RIGHT_SILENCE	2
#define SPECIAL_PSEUDO_STEREO	4

typedef struct {
	int order;
	int shift;
	int32_t runningAverage;
	int position;			/* in the window */
	int16_t *m;			/* order elements */
	int16_t *input;			/* order + APE_WINDOW elements */
	int16_t *delta;			/* order + APE_WINDOW elements */
} apeFilter_t;

typedef struct {
	uint32_t k;
	uint32_t kSum;
	int32_t a[3];			/* prediction history of this channel */
	int32_t b[4];			/* prediction history of the other channel */
	int32_t mA[4];
	int32_t mB[5];
	int32_t lastA;
	int32_t lastOutput;
	int32_t lastB;
	apeFilter_t filter[APE_MAX_FILTERS];
} apeChannel_t;

struct apeDecoder {
	apeRead_t read;
	void *context;
	uint64_t fileSize;
	apeInfo_t info;
	uint32_t version;
	uint32_t finalFrameBlocks;
	uint64_t seekTable;		/* its place in the file */
	uint32_t firstFrame;		/* place of the first frame */
	int16_t *filterMemory;
	/* current frame */
	uint32_t blocksLeft;
	uint32_t special;
	int32_t lastX;
	int isDamaged;
	/* input */
	uint64_t inputOffset;
	uint32_t inputPosition;
	uint32_t inputCount;
	uint32_t missingBytes;
	/* range coder */
	uint32_t low;
	uint32_t range;
	uint32_t buffer;
	apeChannel_t channel[2];
	uint8_t input[APE_INPUT_SIZE];
};

static const uint32_t rangeTotal1[65] = { 0,14824,28224,39348,47855,53994,58171,60926,62682,63786,64463,64878,65126,65276,65365,65419,65450,65469,65480,65487,65491,65493,65494,65495,65496,65497,65498,65499,65500,65501,65502,65503,65504,65505,65506,65507,65508,65509,65510,65511,65512,65513,65514,65515,65516,65517,65518,65519,65520,65521,65522,65523,65524,65525,65526,65527,65528,65529,65530,65531,65532,65533,65534,65535,65536 };
static const uint32_t rangeTotal2[65] = { 0,19578,36160,48417,56323,60899,63265,64435,64971,65232,65351,65416,65447,65466,65476,65482,65485,65488,65490,65491,65492,65493,65494,65495,65496,65497,65498,65499,65500,65501,65502,65503,65504,65505,65506,65507,65508,65509,65510,65511,65512,65513,65514,65515,65516,65517,65518,65519,65520,65521,65522,65523,65524,65525,65526,65527,65528,65529,65530,65531,65532,65533,65534,65535,65536 };

static uint32_t le16(const uint8_t *p) { return (uint32_t) p[0] | ((uint32_t) p[1] << 8); }
static uint32_t le32(const uint8_t *p) { return le16(p) | (le16(&p[2]) << 16); }

/* ---------------------------------------------------------------- input --- */

static void fillInput(apeDecoder_t *ape)
{
	size_t count = ape->read(ape->context, ape->inputOffset, ape->input, APE_INPUT_SIZE);
	if (count < APE_INPUT_SIZE)
		memset(&ape->input[count], 0, APE_INPUT_SIZE - count);
	ape->inputCount = (uint32_t) count;
	ape->inputOffset += APE_INPUT_SIZE;
	ape->inputPosition = 0;
}

/* The file is made of 32 bit little endian words read from the highest byte. */
APE_INLINE uint32_t nextByte(apeDecoder_t *ape)
{
	uint32_t position;
	if (ape->inputPosition >= APE_INPUT_SIZE)
		fillInput(ape);
	position = ape->inputPosition++ ^ 3u;
	if (position >= ape->inputCount && ++ape->missingBytes > 16)	/* reading behind the end of the file */
		ape->isDamaged = 1;
	return ape->input[position];
}

/* ---------------------------------------------------------- range coder --- */

/* The functions below work on a copy of the state: local variables stay in
 * registers, while RAM of the microcontroller is slow without a data cache. */
typedef struct {
	uint32_t low;
	uint32_t range;
} apeRange_t;

APE_INLINE void normalize(apeDecoder_t *ape, apeRange_t *r)
{
	if (r->range <= APE_BOTTOM) {
		uint32_t buffer = ape->buffer;
		do {
			buffer = (buffer << 8) | nextByte(ape);
			r->low = (r->low << 8) | ((buffer >> 1) & 0xFF);
			r->range <<= 8;
			if (r->range == 0) {		/* damaged data */
				r->range = 0x80000000u;
				r->low = 0;
				ape->isDamaged = 1;
			}
		} while (r->range <= APE_BOTTOM);
		ape->buffer = buffer;
	}
}

APE_INLINE uint32_t takeResult(apeDecoder_t *ape, apeRange_t *r)
{
	uint32_t result;
	if (r->range == 0) {
		r->range = 1;
		ape->isDamaged = 1;
	}
	result = r->low / r->range;
	r->low -= result * r->range;
	return result;
}

APE_INLINE uint32_t decodeDivided(apeDecoder_t *ape, apeRange_t *r, uint32_t divider)
{
	normalize(ape, r);
	r->range /= divider;
	return takeResult(ape, r);
}

APE_INLINE uint32_t decodeShifted(apeDecoder_t *ape, apeRange_t *r, uint32_t shift)
{
	normalize(ape, r);
	r->range >>= shift;
	return takeResult(ape, r);
}

APE_INLINE uint32_t decodeSymbol(apeDecoder_t *ape, apeRange_t *r, const uint32_t *total)
{
	uint32_t value, symbol = 0, start = 0, end;
	normalize(ape, r);
	r->range >>= 16;
	value = r->low / r->range;		/* range > 0: it was above APE_BOTTOM */
	if (value >= 65536) {
		ape->isDamaged = 1;
		value = 0;
		r->low = 0;
	}
	while (value >= (end = total[symbol + 1])) {
		start = end;
		symbol++;
	}
	r->low -= r->range * start;
	r->range *= end - start;
	return symbol;
}

/* rare case: the value does not fit in the table */
static uint32_t decodeLongOverflow(apeDecoder_t *ape, apeRange_t *r)
{
	uint32_t overflow = decodeShifted(ape, r, 16) << 16;
	overflow |= decodeShifted(ape, r, 16);
	return overflow;
}

APE_INLINE void updateK(apeChannel_t *channel, uint32_t value)
{
	channel->kSum += ((value + 1) / 2) - ((channel->kSum + 16) >> 5);
	if (channel->k > 0 && channel->kSum < (16u << channel->k))
		channel->k--;
	else if (channel->k < 27 && channel->kSum >= (32u << channel->k))
		channel->k++;
}

APE_INLINE int32_t toSigned(uint32_t value)
{
	return (value & 1) ? (int32_t) ((value >> 1) + 1) : -(int32_t) (value >> 1);
}

/* files made by version 3.99 and later */
static int32_t decodeValueNew(apeDecoder_t *ape, apeChannel_t *channel)
{
	apeRange_t r = { ape->low, ape->range };
	uint32_t pivot = channel->kSum / 32;
	uint32_t overflow, base, value;
	if (pivot == 0)
		pivot = 1;
	overflow = decodeSymbol(ape, &r, rangeTotal2);
	if (overflow == 63) {
		overflow = decodeLongOverflow(ape, &r);
		if (overflow == 1) {		/* a sign that a different pivot is used */
			pivot = 32768;
			overflow = decodeSymbol(ape, &r, rangeTotal2);
			if (overflow == 63)
				overflow = decodeLongOverflow(ape, &r);
		}
	}
	if (pivot >= 65536) {
		uint32_t bits = 0, shift;
		while ((pivot >> bits) > 0)
			bits++;
		shift = bits - 16;
		base = decodeDivided(ape, &r, (pivot >> shift) + 1) << shift;
		base += decodeDivided(ape, &r, 1u << shift);
	} else {
		base = decodeDivided(ape, &r, pivot);
	}
	ape->low = r.low;
	ape->range = r.range;
	value = base + overflow * pivot;
	updateK(channel, value);
	return toSigned(value);
}

/* files made by versions 3.95 - 3.98 */
static int32_t decodeValueOld(apeDecoder_t *ape, apeChannel_t *channel)
{
	apeRange_t r = { ape->low, ape->range };
	uint32_t overflow = decodeSymbol(ape, &r, rangeTotal1);
	uint32_t k, value;
	if (overflow == 63) {
		k = decodeShifted(ape, &r, 5);
		overflow = 0;
	} else {
		k = (channel->k < 1) ? 0 : channel->k - 1;
	}
	if (k > 31) {
		k = 0;
		ape->isDamaged = 1;
	}
	if (k <= 16) {
		value = decodeShifted(ape, &r, k);
	} else {
		value = decodeShifted(ape, &r, 16);
		value |= decodeShifted(ape, &r, k - 16) << 16;
	}
	ape->low = r.low;
	ape->range = r.range;
	value += overflow << k;
	updateK(channel, value);
	return toSigned(value);
}

/* -------------------------------------------------------------- filters --- */

/* dot product of input and m, together with m += delta * direction */
APE_INLINE int32_t filterStep(int16_t *m, const int16_t *input, const int16_t *delta, int order, int direction)
{
	uint32_t dot = 0;
#ifdef APE_USE_DSP
	int count = order / 16;		/* order is a multiple of 16 */
#define PAIR(OPERATION)								\
	{									\
		int32_t mPair, inputPair, deltaPair;				\
		memcpy(&mPair, m, 4);						\
		memcpy(&inputPair, input, 4);					\
		memcpy(&deltaPair, delta, 4);					\
		dot = (uint32_t) __smlad(mPair, inputPair, (int32_t) dot);	\
		mPair = OPERATION(mPair, deltaPair);				\
		memcpy(m, &mPair, 4);						\
		m += 2; input += 2; delta += 2;					\
	}
#define PAIR4(OPERATION)	PAIR(OPERATION) PAIR(OPERATION) PAIR(OPERATION) PAIR(OPERATION)
	if (direction > 0) {
		while (count--) { PAIR4(__sadd16) PAIR4(__sadd16) }
	} else if (direction < 0) {
		while (count--) { PAIR4(__ssub16) PAIR4(__ssub16) }
	} else {
		count *= 4;
		while (count--) {
			int32_t mPair[2], inputPair[2];
			memcpy(mPair, m, 8);
			memcpy(inputPair, input, 8);
			dot = (uint32_t) __smlad(mPair[0], inputPair[0], (int32_t) dot);
			dot = (uint32_t) __smlad(mPair[1], inputPair[1], (int32_t) dot);
			m += 4; input += 4;
		}
	}
#undef PAIR4
#undef PAIR
#else
	int i;
	for (i = 0; i < order; i++) {
		dot += (uint32_t) ((int32_t) m[i] * input[i]);
		m[i] = (int16_t) (m[i] + delta[i] * direction);
	}
#endif
	return (int32_t) dot;
}

APE_INLINE int32_t filterDecompress(apeFilter_t *filter, int32_t value, int isNew)
{
	const int order = filter->order;
	int16_t *input = &filter->input[filter->position + order];
	int16_t *delta = &filter->delta[filter->position + order];
	const int direction = (value < 0) - (value > 0);	/* the SDK: negative adds, positive subtracts */
	const int32_t dot = filterStep(filter->m, input - order, delta - order, order, direction);
	const int32_t output = (int32_t) ((uint32_t) value + (uint32_t) ((int32_t) ((uint32_t) dot + (1u << (filter->shift - 1))) >> filter->shift));

	if (isNew) {
		const int32_t absolute = (output < 0) ? (int32_t) (0u - (uint32_t) output) : output;
		const int32_t average = filter->runningAverage;
		if (absolute > (int64_t) average * 3)
			delta[0] = (int16_t) (((output >> 25) & 64) - 32);
		else if (absolute > (int64_t) average * 4 / 3)
			delta[0] = (int16_t) (((output >> 26) & 32) - 16);
		else if (absolute > 0)
			delta[0] = (int16_t) (((output >> 27) & 16) - 8);
		else
			delta[0] = 0;
		filter->runningAverage += (int32_t) ((uint32_t) absolute - (uint32_t) average) / 16;
		delta[-1] >>= 1;
		delta[-2] >>= 1;
		delta[-8] >>= 1;
	} else {
		delta[0] = (output == 0) ? 0 : (int16_t) (((output >> 28) & 8) - 4);
		delta[-4] >>= 1;
		delta[-8] >>= 1;
	}
	input[0] = (output > 32767) ? 32767 : ((output < -32768) ? -32768 : (int16_t) output);

	if (++filter->position == APE_WINDOW) {
		memmove(filter->input, &filter->input[APE_WINDOW], (size_t) order * sizeof(int16_t));
		memmove(filter->delta, &filter->delta[APE_WINDOW], (size_t) order * sizeof(int16_t));
		filter->position = 0;
	}
	return output;
}

APE_INLINE int32_t signOf(int32_t value) { return (value > 0) - (value < 0); }
APE_INLINE uint32_t multiply(int32_t a, int32_t b) { return (uint32_t) a * (uint32_t) b; }

static int32_t predict(apeChannel_t *channel, int32_t valueA, int32_t valueB, int isNew)
{
	int32_t a0, a1, a2, a3, b0, b1, b2, b3, b4, current, output;
	uint32_t sumA, sumB;
	int i;

	for (i = APE_MAX_FILTERS - 1; i >= 0; i--)
		if (channel->filter[i].order != 0)
			valueA = filterDecompress(&channel->filter[i], valueA, isNew);

	a0 = channel->lastA;
	a1 = (int32_t) ((uint32_t) a0 - (uint32_t) channel->a[0]);
	a2 = channel->a[1];
	a3 = channel->a[2];
	channel->a[0] = a0;
	channel->a[1] = a1;
	channel->a[2] = a2;
	b0 = (int32_t) ((uint32_t) valueB - (uint32_t) ((int32_t) multiply(channel->lastB, 31) >> 5));
	b1 = (int32_t) ((uint32_t) b0 - (uint32_t) channel->b[0]);
	b2 = channel->b[1];
	b3 = channel->b[2];
	b4 = channel->b[3];
	channel->lastB = valueB;
	channel->b[0] = b0;
	channel->b[1] = b1;
	channel->b[2] = b2;
	channel->b[3] = b3;

	{
		int32_t *mA = channel->mA, *mB = channel->mB;
		const int32_t direction = signOf(valueA);
		/* prediction and adaptation of one coefficient in one step */
#define STEP(SUM, M, X)	{ const int32_t m = (M); SUM += multiply(X, m); (M) = m + signOf(X) * direction; }
		sumA = 0;
		STEP(sumA, mA[0], a0)
		STEP(sumA, mA[1], a1)
		STEP(sumA, mA[2], a2)
		STEP(sumA, mA[3], a3)
		sumB = 0;
		STEP(sumB, mB[0], b0)
		STEP(sumB, mB[1], b1)
		STEP(sumB, mB[2], b2)
		STEP(sumB, mB[3], b3)
		STEP(sumB, mB[4], b4)
#undef STEP
	}
	current = (int32_t) ((uint32_t) valueA + (uint32_t) ((int32_t) (sumA + (uint32_t) ((int32_t) sumB >> 1)) >> 10));
	output = (int32_t) ((uint32_t) current + (uint32_t) ((int32_t) multiply(channel->lastOutput, 31) >> 5));
	channel->lastA = current;
	channel->lastOutput = output;
	return output;
}

static void resetChannel(apeChannel_t *channel)
{
	int i;
	channel->k = 10;
	channel->kSum = (1u << 10) * 16;
	memset(channel->a, 0, sizeof(channel->a));
	memset(channel->b, 0, sizeof(channel->b));
	memset(channel->mB, 0, sizeof(channel->mB));
	channel->mA[0] = 360;
	channel->mA[1] = 317;
	channel->mA[2] = -109;
	channel->mA[3] = 98;
	channel->lastA = 0;
	channel->lastOutput = 0;
	channel->lastB = 0;
	for (i = 0; i < APE_MAX_FILTERS; i++) {
		apeFilter_t *filter = &channel->filter[i];
		if (filter->order != 0) {
			memset(filter->m, 0, (size_t) filter->order * sizeof(int16_t));
			memset(filter->input, 0, (size_t) (filter->order + APE_WINDOW) * sizeof(int16_t));
			memset(filter->delta, 0, (size_t) (filter->order + APE_WINDOW) * sizeof(int16_t));
			filter->position = 0;
			filter->runningAverage = 0;
		}
	}
}

static int createFilters(apeDecoder_t *ape)
{
	static const struct { uint16_t level; uint16_t order[APE_MAX_FILTERS]; uint8_t shift[APE_MAX_FILTERS]; } sets[] = {
		{ 1000, { 0, 0, 0 }, { 0, 0, 0 } },
		{ 2000, { 16, 0, 0 }, { 11, 0, 0 } },
		{ 3000, { 64, 0, 0 }, { 11, 0, 0 } },
		{ 4000, { 256, 32, 0 }, { 13, 10, 0 } },
		{ 5000, { 1280, 256, 16 }, { 15, 13, 11 } }
	};
	size_t set, elements = 0;
	int16_t *memory;
	uint32_t c;
	int i;
	for (set = 0; set < sizeof(sets) / sizeof(sets[0]); set++)
		if (sets[set].level == ape->info.compressionLevel)
			break;
	if (set == sizeof(sets) / sizeof(sets[0]))
		return 0;
	for (i = 0; i < APE_MAX_FILTERS; i++)
		if (sets[set].order[i] != 0)
			elements += (size_t) sets[set].order[i] * 3 + APE_WINDOW * 2;
	if (elements == 0)
		return 1;
	memory = (int16_t *) malloc(elements * ape->info.channels * sizeof(int16_t));
	if (memory == NULL)
		return 0;
	ape->filterMemory = memory;
	for (c = 0; c < ape->info.channels; c++) {
		for (i = 0; i < APE_MAX_FILTERS; i++) {
			apeFilter_t *filter = &ape->channel[c].filter[i];
			const int order = sets[set].order[i];
			filter->order = order;
			filter->shift = sets[set].shift[i];
			if (order != 0) {
				filter->m = memory;
				memory += order;
				filter->input = memory;
				memory += order + APE_WINDOW;
				filter->delta = memory;
				memory += order + APE_WINDOW;
			}
		}
	}
	return 1;
}

/* --------------------------------------------------------------- public --- */

static int readHeader(apeDecoder_t *ape)
{
	uint8_t h[52];
	apeInfo_t *info = &ape->info;
	if (ape->read(ape->context, 0, h, 32) != 32 || memcmp(h, "MAC ", 4) != 0)
		return 0;
	ape->version = le16(&h[4]);
	if (ape->version < 3950)
		return 0;
	if (ape->version >= 3980) {
		const uint32_t descriptorBytes = le32(&h[8]);
		const uint32_t headerBytes = le32(&h[12]);
		uint8_t a[24];
		if (descriptorBytes < 52 || headerBytes < 24 || descriptorBytes > 65536 || headerBytes > 65536
				|| le32(&h[16]) / 4 == 0 || ape->read(ape->context, descriptorBytes, a, sizeof(a)) != sizeof(a)
				|| (le16(&a[2]) & FLAG_FLOATING_POINT) != 0)
			return 0;
		info->compressionLevel = le16(&a[0]);
		info->blocksPerFrame = le32(&a[4]);
		ape->finalFrameBlocks = le32(&a[8]);
		info->totalFrames = le32(&a[12]);
		info->bitsPerSample = le16(&a[16]);
		info->channels = le16(&a[18]);
		info->sampleRate = le32(&a[20]);
		ape->seekTable = (uint64_t) descriptorBytes + headerBytes;
		if (info->totalFrames > le32(&h[16]) / 4)
			return 0;
	} else {
		const uint32_t flags = le16(&h[8]);
		info->compressionLevel = le16(&h[6]);
		info->channels = le16(&h[10]);
		info->sampleRate = le32(&h[12]);
		info->totalFrames = le32(&h[24]);
		ape->finalFrameBlocks = le32(&h[28]);
		info->blocksPerFrame = 73728 * 4;
		info->bitsPerSample = (flags & FLAG_8_BIT) ? 8 : ((flags & FLAG_24_BIT) ? 24 : 16);
		ape->seekTable = 32 + ((flags & FLAG_PEAK_LEVEL) ? 4 : 0) + ((flags & FLAG_SEEK_ELEMENTS) ? 4 : 0)
				+ ((flags & FLAG_CREATE_WAV_HEADER) ? 0 : (uint64_t) le32(&h[16]));
	}
	if (info->totalFrames == 0 || info->blocksPerFrame == 0 || info->blocksPerFrame > 10000000
			|| ape->finalFrameBlocks > info->blocksPerFrame || info->channels < 1 || info->channels > 2
			|| (info->bitsPerSample != 8 && info->bitsPerSample != 16 && info->bitsPerSample != 24)
			|| ape->read(ape->context, ape->seekTable, h, 4) != 4)
		return 0;
	ape->firstFrame = le32(h);
	info->totalBlocks = (uint64_t) (info->totalFrames - 1) * info->blocksPerFrame + ape->finalFrameBlocks;
	return 1;
}

apeDecoder_t *apeOpen(apeRead_t read, void *context, uint64_t fileSize, apeInfo_t *info)
{
	apeDecoder_t *ape = (apeDecoder_t *) calloc(1, sizeof(*ape));
	if (ape == NULL)
		return NULL;
	ape->read = read;
	ape->context = context;
	ape->fileSize = fileSize;
	if (!readHeader(ape) || !createFilters(ape)) {
		apeClose(ape);
		return NULL;
	}
	*info = ape->info;
	return ape;
}

void apeClose(apeDecoder_t *ape)
{
	if (ape != NULL) {
		free(ape->filterMemory);
		free(ape);
	}
}

int apeStartFrame(apeDecoder_t *ape, uint32_t frame)
{
	uint8_t entry[4];
	uint32_t offset, skip, header, i;
	ape->blocksLeft = 0;
	if (frame >= ape->info.totalFrames || ape->read(ape->context, ape->seekTable + (uint64_t) frame * 4, entry, 4) != 4)
		return -1;
	offset = le32(entry);
	if (offset < ape->firstFrame || offset >= ape->fileSize)
		return -1;
	/* words are counted from the first frame */
	skip = (offset - ape->firstFrame) & 3;
	ape->inputOffset = offset - skip;
	ape->inputPosition = APE_INPUT_SIZE;
	ape->missingBytes = 0;
	ape->isDamaged = 0;
	while (skip--)
		(void) nextByte(ape);
	header = 0;
	for (i = 0; i < 4; i++)
		header = (header << 8) | nextByte(ape);	/* checksum, not verified */
	ape->special = 0;
	if (header & 0x80000000u)
		for (i = 0; i < 4; i++)
			ape->special = (ape->special << 8) | nextByte(ape);
	for (i = 0; i < ape->info.channels; i++)
		resetChannel(&ape->channel[i]);
	(void) nextByte(ape);
	ape->buffer = nextByte(ape);
	ape->low = ape->buffer >> 1;
	ape->range = 1u << 7;
	ape->lastX = 0;
	ape->blocksLeft = (frame == ape->info.totalFrames - 1) ? ape->finalFrameBlocks : ape->info.blocksPerFrame;
	return ape->isDamaged ? -1 : 0;
}

APE_INLINE int16_t to16(apeDecoder_t *ape, int32_t value, uint32_t bits)
{
	if ((uint32_t) value + (1u << (bits - 1)) >= (1u << bits))	/* impossible in a good file: compression is lossless */
		ape->isDamaged = 1;
	if (bits == 24)
		value >>= 8;
	value = (value > 32767) ? 32767 : ((value < -32768) ? -32768 : value);
	return (bits == 8) ? (int16_t) (((value > 127) ? 127 : ((value < -128) ? -128 : value)) * 256) : (int16_t) value;
}

int apeDecode(apeDecoder_t *ape, int16_t *output, int maxBlocks)
{
	const uint32_t bits = ape->info.bitsPerSample;
	const int isNewCoder = ape->version >= 3990;
	const int isNewFilter = ape->version >= 3980;
	const int blocks = ((uint32_t) maxBlocks < ape->blocksLeft) ? maxBlocks : (int) ape->blocksLeft;
	const uint32_t silence = (ape->info.channels == 2) ? (SPECIAL_LEFT_SILENCE | SPECIAL_RIGHT_SILENCE) : SPECIAL_LEFT_SILENCE;
	int i;
	if (blocks <= 0)
		return 0;
	if ((ape->special & silence) == silence) {
		memset(output, 0, (size_t) blocks * ape->info.channels * sizeof(int16_t));
	} else if (ape->info.channels == 2 && !(ape->special & SPECIAL_PSEUDO_STEREO)) {
		apeChannel_t *channelX = &ape->channel[0], *channelY = &ape->channel[1];
		int32_t lastX = ape->lastX;
		for (i = 0; i < blocks; i++) {
			const int32_t codeY = isNewCoder ? decodeValueNew(ape, channelY) : decodeValueOld(ape, channelY);
			const int32_t codeX = isNewCoder ? decodeValueNew(ape, channelX) : decodeValueOld(ape, channelX);
			const int32_t y = predict(channelY, codeY, lastX, isNewFilter);
			const int32_t x = predict(channelX, codeX, y, isNewFilter);
			const int32_t first = (int32_t) ((uint32_t) x - (uint32_t) (y / 2));
			lastX = x;
			output[2 * i] = to16(ape, first, bits);
			output[2 * i + 1] = to16(ape, (int32_t) ((uint32_t) first + (uint32_t) y), bits);
		}
		ape->lastX = lastX;
	} else {
		for (i = 0; i < blocks; i++) {
			const int32_t code = isNewCoder ? decodeValueNew(ape, &ape->channel[0]) : decodeValueOld(ape, &ape->channel[0]);
			const int16_t value = to16(ape, predict(&ape->channel[0], code, 0, isNewFilter), bits);
			if (ape->info.channels == 2) {
				output[2 * i] = value;
				output[2 * i + 1] = value;
			} else {
				output[i] = value;
			}
		}
	}
	if (ape->isDamaged) {
		ape->blocksLeft = 0;
		return -1;
	}
	ape->blocksLeft -= (uint32_t) blocks;
	return blocks;
}

/* --------------------------------------------------------------- state --- */

typedef struct {
	uint32_t blocksLeft;
	uint32_t special;
	int32_t lastX;
	uint64_t inputOffset;
	uint32_t inputPosition;
	uint32_t missingBytes;
	uint32_t low;
	uint32_t range;
	uint32_t buffer;
	apeChannel_t channel[2];	/* with pointers to the memory of the filters */
} apeState_t;				/* then m, input and delta of every filter, order elements each */

size_t apeGetStateSize(const apeDecoder_t *ape)
{
	size_t size = sizeof(apeState_t);
	uint32_t c;
	int i;
	for (c = 0; c < ape->info.channels; c++)
		for (i = 0; i < APE_MAX_FILTERS; i++)
			size += (size_t) ape->channel[c].filter[i].order * 3 * sizeof(int16_t);
	return (size + 7) & ~(size_t) 7;
}

void apeSaveState(const apeDecoder_t *ape, void *state)
{
	apeState_t *s = (apeState_t *) state;
	int16_t *memory = (int16_t *) (s + 1);
	uint32_t c;
	int i;
	s->blocksLeft = ape->blocksLeft;
	s->special = ape->special;
	s->lastX = ape->lastX;
	s->inputOffset = ape->inputOffset;
	s->inputPosition = ape->inputPosition;
	s->missingBytes = ape->missingBytes;
	s->low = ape->low;
	s->range = ape->range;
	s->buffer = ape->buffer;
	memcpy(s->channel, ape->channel, sizeof(s->channel));
	for (c = 0; c < ape->info.channels; c++) {
		for (i = 0; i < APE_MAX_FILTERS; i++) {
			const apeFilter_t *filter = &ape->channel[c].filter[i];
			const size_t order = (size_t) filter->order;
			if (order == 0)
				continue;
			memcpy(memory, filter->m, order * sizeof(int16_t));
			memcpy(memory + order, &filter->input[filter->position], order * sizeof(int16_t));
			memcpy(memory + 2 * order, &filter->delta[filter->position], order * sizeof(int16_t));
			memory += 3 * order;
			s->channel[c].filter[i].position = 0;	/* only the used part of the window is saved */
		}
	}
}

void apeLoadState(apeDecoder_t *ape, const void *state)
{
	const apeState_t *s = (const apeState_t *) state;
	const int16_t *memory = (const int16_t *) (s + 1);
	uint32_t c;
	int i;
	ape->blocksLeft = s->blocksLeft;
	ape->special = s->special;
	ape->lastX = s->lastX;
	ape->isDamaged = 0;
	if (ape->inputOffset != s->inputOffset) {	/* another part of the file is in the buffer */
		ape->inputOffset = s->inputOffset - APE_INPUT_SIZE;
		fillInput(ape);
	}
	ape->inputPosition = s->inputPosition;
	ape->missingBytes = s->missingBytes;
	ape->low = s->low;
	ape->range = s->range;
	ape->buffer = s->buffer;
	memcpy(ape->channel, s->channel, sizeof(ape->channel));
	for (c = 0; c < ape->info.channels; c++) {
		for (i = 0; i < APE_MAX_FILTERS; i++) {
			apeFilter_t *filter = &ape->channel[c].filter[i];
			const size_t order = (size_t) filter->order;
			if (order == 0)
				continue;
			memcpy(filter->m, memory, order * sizeof(int16_t));
			memcpy(filter->input, memory + order, order * sizeof(int16_t));
			memcpy(filter->delta, memory + 2 * order, order * sizeof(int16_t));
			memory += 3 * order;
		}
	}
}
