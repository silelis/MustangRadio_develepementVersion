/*
 * device_audioFilesPlayer_musepack.cpp
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Dekoder Musepack odtwarzacza plików audio (.mpc, SV7 i SV8). Biblioteka
 * libmpcdec, licencja BSD - patrz device_audioFilesPlayer_musepackLibrary.c.
 */

#include <SileliS_code/device_audioFilesPlayer_codecs/musepack/device_audioFilesPlayer_musepack.h>

#ifdef AUDIO_CODEC_MUSEPACK

#pragma GCC optimize ("O2")	//także w Debug (-O0)

#include <new>

audioFilesPlayerDecoderMusepack::audioFilesPlayerDecoderMusepack(void) :
		reader { readBytes, setPosition, getPosition, getLength, canSeek, this }, pMusepack(nullptr), position(0), pFrame(nullptr), frameSamples(0), frameUsed(0) {
	if (!file.isOpen()) {
		return;
	}
	pFrame = new (std::nothrow) float[MPC_DECODER_BUFFER_LENGTH];
	if (pFrame == nullptr) {
		return;
	}
	pMusepack = mpc_demux_init(&reader);
	if (pMusepack == nullptr) {
		return;
	}
	mpc_streaminfo info;
	mpc_demux_get_info(pMusepack, &info);
	const int64_t length = mpc_streaminfo_get_length_samples(&info);
	sampleRate = info.sample_freq;
	channels = (uint8_t) info.channels;
	if ((length > 0) && (sampleRate >= MIN_SAMPLE_RATE) && (sampleRate <= MAX_SAMPLE_RATE) && (channels >= 1) && (channels <= 2)) {
		totalSamples = (uint64_t) length;
	}
}

audioFilesPlayerDecoderMusepack::~audioFilesPlayerDecoderMusepack(void) {
	if (pMusepack != nullptr) {
		mpc_demux_exit(pMusepack);
	}
	delete[] pFrame;
}

mpc_int32_t audioFilesPlayerDecoderMusepack::readBytes(mpc_reader *pReader, void *pBuffer, mpc_int32_t size) {
	audioFilesPlayerDecoderMusepack *pThis = (audioFilesPlayerDecoderMusepack*) pReader->data;
	if (size <= 0) {
		return 0;
	}
	const size_t count = pThis->file.read(pThis->file.getAudioStart() + pThis->position, pBuffer, (size_t) size);
	pThis->position += count;
	return (mpc_int32_t) count;
}

mpc_int32_t audioFilesPlayerDecoderMusepack::getLength(mpc_reader *pReader) {
	const audioFilesPlayerDecoderMusepack *pThis = (const audioFilesPlayerDecoderMusepack*) pReader->data;
	return (mpc_int32_t) (pThis->file.getSize() - pThis->file.getAudioStart());
}

mpc_bool_t audioFilesPlayerDecoderMusepack::setPosition(mpc_reader *pReader, mpc_int32_t position) {
	if ((position < 0) || (position > getLength(pReader))) {
		return MPC_FALSE;
	}
	((audioFilesPlayerDecoderMusepack*) pReader->data)->position = (uint64_t) position;
	return MPC_TRUE;
}

mpc_int32_t audioFilesPlayerDecoderMusepack::getPosition(mpc_reader *pReader) {
	return (mpc_int32_t) ((const audioFilesPlayerDecoderMusepack*) pReader->data)->position;
}

mpc_bool_t audioFilesPlayerDecoderMusepack::canSeek(mpc_reader *pReader) {
	(void) pReader;
	return MPC_TRUE;
}

bool audioFilesPlayerDecoderMusepack::seekTo(uint64_t sample) {
	frameSamples = 0;
	frameUsed = 0;
	return mpc_demux_seek_sample(pMusepack, sample) == MPC_STATUS_OK;
}

size_t audioFilesPlayerDecoderMusepack::decodePart(int16_t *pPcm, size_t maxSamples) {
	size_t done = 0;
	while (done < maxSamples) {
		if (frameUsed >= frameSamples) {
			mpc_frame_info frame = { };
			frame.buffer = pFrame;
			frameUsed = 0;
			frameSamples = 0;
			if ((mpc_demux_decode(pMusepack, &frame) != MPC_STATUS_OK) || (frame.bits == -1)) {
				break;
			}
			frameSamples = frame.samples;
		}
		const size_t left = frameSamples - frameUsed;
		const size_t count = ((maxSamples - done) < left) ? (maxSamples - done) : left;
		for (size_t i = 0; i < count * channels; i++) {
			const float value = pFrame[frameUsed * channels + i] * 32768.0f;
			pPcm[done * channels + i] = (value >= 32767.0f) ? 32767 : ((value > -32768.0f) ? (int16_t) (int32_t) (value + ((value < 0.0f) ? -0.5f : 0.5f)) : -32768);	//także NaN -> -32768
		}
		frameUsed += count;
		done += count;
	}
	return done;
}

#endif /* AUDIO_CODEC_MUSEPACK */
