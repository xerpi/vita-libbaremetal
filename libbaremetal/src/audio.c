/* SPDX-License-Identifier: MIT */
#include "audio.h"
#include "dmac.h"
#include "i2s.h"
#include "spdif.h"
#include "wm8962.h"

#define AUDIO_DMAC_CHANNEL (DMAC4_BASE + DMAC_CHANNEL(0))

static struct dmac_device audio_dmac_device(const struct audio *audio)
{
	return audio->type == AUDIO_TYPE_HDMI ? spdif_get_dmac_device()
					      : i2s_get_dmac_device(I2S_PORT_7);
}

int audio_init(struct audio *audio, enum audio_type type)
{
	*audio = (struct audio){ .type = type };

	switch (type) {
	case AUDIO_TYPE_NONE:
		break;
	case AUDIO_TYPE_WM8962:
		i2s_start(I2S_PORT_3);
		i2s_start(I2S_PORT_7);
		if (wm8962_init() < 0)
			return -1;
		return wm8962_set_outputs(WM8962_OUTPUT_SPEAKERS);
	case AUDIO_TYPE_HDMI:
		spdif_start();
		return 0;
	}
	return -1;
}

void audio_exit(struct audio *audio)
{
	(void)!audio_stop(audio);

	switch (audio->type) {
	case AUDIO_TYPE_NONE:
		break;
	case AUDIO_TYPE_WM8962:
		(void)!wm8962_exit();
		i2s_stop(I2S_PORT_7);
		i2s_stop(I2S_PORT_3);
		break;
	case AUDIO_TYPE_HDMI:
		spdif_stop();
		break;
	}
	audio->type = AUDIO_TYPE_NONE;
}

int audio_play(struct audio *audio, const uint32_t *frames, uint32_t count,
	       bool loop)
{
	if (audio->type == AUDIO_TYPE_NONE || count == 0 ||
	    count > AUDIO_FRAMES_MAX || count % AUDIO_BLOCK_FRAMES != 0 ||
	    audio_stop(audio) < 0) {
		return -1;
	}

	const struct dmac_device device = audio_dmac_device(audio);

	audio->frames = count;
	dmac_tag_to_device(&audio->tag, &device, frames,
			   count * sizeof(*frames),
			   loop ? &audio->tag : nullptr);
	dsb();
	dmac_start(AUDIO_DMAC_CHANNEL, &audio->tag);
	return 0;
}

int audio_stop(const struct audio *audio)
{
	return audio_is_playing(audio) ? dmac_stop(AUDIO_DMAC_CHANNEL) : 0;
}

bool audio_is_playing(const struct audio *audio)
{
	return audio->type != AUDIO_TYPE_NONE &&
	       dmac_is_busy(AUDIO_DMAC_CHANNEL);
}

uint32_t audio_get_position(const struct audio *audio)
{
	if (!audio_is_playing(audio))
		return audio->frames;

	const uint32_t left =
		dmac_get_remaining(AUDIO_DMAC_CHANNEL) / sizeof(uint32_t);

	/* More than all of it is the moment before the tag starts (again) */
	return left > audio->frames ? 0 : audio->frames - left;
}
