#pragma once

#include <stddef.h>
#include <stdint.h>

/**
 * Real-time PCM to AC-3 (Dolby Digital) encoder, used to carry surround sound to TVs that only pass
 * multichannel audio to an external receiver/soundbar as a Dolby bitstream.
 */
typedef struct ac3_encoder_t ac3_encoder_t;

/**
 * Called once for every complete AC-3 frame (1536 samples per channel, 32 ms at 48 kHz).
 */
typedef void (*ac3_encoder_output_cb)(const unsigned char *frame, size_t size, void *userdata);

/**
 * @param channels   Input channel count. Only 6 (5.1) is supported.
 * @param sample_rate 48000 (or 44100 / 32000).
 * @param bitrate    AC-3 bitrate in bit/s, e.g. 640000.
 * @param channel_map For each AC-3 output channel in FFmpeg 5.1(side) order (FL, FR, FC, LFE, SL, SR), the index of
 *                   the matching channel in the interleaved input.
 */
ac3_encoder_t *ac3_encoder_create(int channels, int sample_rate, int bitrate, const uint8_t channel_map[6],
                                  ac3_encoder_output_cb cb, void *userdata);

/**
 * Queue interleaved S16 PCM. Complete frames are encoded and handed to the callback as soon as they are available.
 * @return 0 on success, negative on error
 */
int ac3_encoder_feed(ac3_encoder_t *encoder, const int16_t *pcm, int samples_per_channel);

void ac3_encoder_destroy(ac3_encoder_t *encoder);
