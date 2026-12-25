/* SPDX-License-Identifier: MIT */
#ifndef AUDIO_H
#define AUDIO_H

#include <stdint.h>
#include "dmac_regs.h"

#define AUDIO_SAMPLE_RATE 48000

/*
 * A frame is one word, 16 bits for each channel. What is played has a multiple of
 * AUDIO_BLOCK_FRAMES of them, up to AUDIO_FRAMES_MAX.
 */
#define AUDIO_FRAME(left, right) \
	((uint32_t)(uint16_t)(right) << 16 | (uint16_t)(left))
#define AUDIO_BLOCK_FRAMES 64
#define AUDIO_FRAMES_MAX   (0x1000000 / 4 - AUDIO_BLOCK_FRAMES)

enum audio_type {
	AUDIO_TYPE_NONE,
	AUDIO_TYPE_WM8962, /* Codec with speakers and headphones, on I2S */
	AUDIO_TYPE_HDMI,   /* S/PDIF to the HDMI chip */
};

/* The sound state, filled by audio_init() and kept by the caller while it plays */
struct audio {
	/* Read by the DMA controller */
	struct dmac_tag tag;
	enum audio_type type;
	uint32_t frames; /* Of what was played last */
};

/*
 * Start the output board_get() has in its audio field. HDMI needs display_init() before or
 * after it for the HDMI chip. The codec plays on its speakers at WM8962_VOLUME_INIT,
 * wm8962.h has the headphones and the volume. -1 without an output or when the codec does
 * not answer.
 */
[[nodiscard]] int audio_init(struct audio *audio, enum audio_type type);
/* Stop and turn everything off */
void audio_exit(struct audio *audio);
/*
 * Play frames from memory in the background, once or again and again. It stops what was
 * played before. With loop the memory can be written again behind audio_get_position(), to
 * play a stream. -1 for a wrong number of frames or when the old sound does not stop.
 */
[[nodiscard]] int audio_play(struct audio *audio, const uint32_t *frames,
			     uint32_t count, bool loop);
/* -1 when it does not stop */
[[nodiscard]] int audio_stop(const struct audio *audio);
bool audio_is_playing(const struct audio *audio);
/*
 * The first frame that is not in the output yet, in steps of a block. It is heard once the
 * buffer of the output is empty, up to 2 ms later or 11 ms on HDMI.
 */
uint32_t audio_get_position(const struct audio *audio);

#endif
