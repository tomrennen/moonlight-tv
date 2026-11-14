#include "ac3_encoder.h"

#include <stdlib.h>
#include <string.h>

#include <libavcodec/avcodec.h>
#include <libavutil/channel_layout.h>
#include <libavutil/frame.h>

#include "logging.h"

#define AC3_CHANNELS 6

struct ac3_encoder_t {
    AVCodecContext *ctx;
    AVFrame *frame;
    AVPacket *packet;
    uint8_t channel_map[AC3_CHANNELS];
    int frame_size;
    /* Interleaved S16 samples waiting for a complete frame, already in AC-3 channel order. */
    int16_t *pending;
    int pending_samples;
    ac3_encoder_output_cb cb;
    void *userdata;
};

static const AVCodec *find_encoder() {
    /* Prefer the fixed-point encoder: the TV SoCs are ARM cores where it is cheaper than the float one. */
    const AVCodec *codec = avcodec_find_encoder_by_name("ac3_fixed");
    if (codec == NULL) {
        codec = avcodec_find_encoder_by_name("ac3");
    }
    return codec;
}

static enum AVSampleFormat pick_sample_fmt(const AVCodec *codec) {
    const enum AVSampleFormat *fmts = NULL;
    int num_fmts = 0;
#if LIBAVCODEC_VERSION_INT >= AV_VERSION_INT(61, 13, 100)
    if (avcodec_get_supported_config(NULL, codec, AV_CODEC_CONFIG_SAMPLE_FORMAT, 0, (const void **) &fmts,
                                     &num_fmts) < 0) {
        fmts = NULL;
    }
#else
    fmts = codec->sample_fmts;
    if (fmts != NULL) {
        while (fmts[num_fmts] != AV_SAMPLE_FMT_NONE) num_fmts++;
    }
#endif
    for (int i = 0; fmts != NULL && i < num_fmts; i++) {
        switch (fmts[i]) {
            case AV_SAMPLE_FMT_S16P:
            case AV_SAMPLE_FMT_S32P:
            case AV_SAMPLE_FMT_FLTP:
                return fmts[i];
            default:
                break;
        }
    }
    return AV_SAMPLE_FMT_NONE;
}

ac3_encoder_t *ac3_encoder_create(int channels, int sample_rate, int bitrate, const uint8_t channel_map[6],
                                  ac3_encoder_output_cb cb, void *userdata) {
    if (channels != AC3_CHANNELS || cb == NULL) {
        commons_log_error("AC3", "Unsupported channel count %d", channels);
        return NULL;
    }
    const AVCodec *codec = find_encoder();
    if (codec == NULL) {
        commons_log_error("AC3", "No AC-3 encoder available in libavcodec");
        return NULL;
    }
    enum AVSampleFormat fmt = pick_sample_fmt(codec);
    if (fmt == AV_SAMPLE_FMT_NONE) {
        commons_log_error("AC3", "Encoder %s has no supported planar sample format", codec->name);
        return NULL;
    }
    ac3_encoder_t *enc = calloc(1, sizeof(ac3_encoder_t));
    if (enc == NULL) {
        return NULL;
    }
    memcpy(enc->channel_map, channel_map, AC3_CHANNELS);
    enc->cb = cb;
    enc->userdata = userdata;

    enc->ctx = avcodec_alloc_context3(codec);
    if (enc->ctx == NULL) {
        goto error;
    }
    enc->ctx->sample_rate = sample_rate;
    enc->ctx->sample_fmt = fmt;
    enc->ctx->bit_rate = bitrate;
    av_channel_layout_from_mask(&enc->ctx->ch_layout, AV_CH_LAYOUT_5POINT1);
    int rc = avcodec_open2(enc->ctx, codec, NULL);
    if (rc < 0) {
        commons_log_error("AC3", "avcodec_open2 failed: %d", rc);
        goto error;
    }
    enc->frame_size = enc->ctx->frame_size > 0 ? enc->ctx->frame_size : 1536;

    enc->frame = av_frame_alloc();
    enc->packet = av_packet_alloc();
    enc->pending = calloc((size_t) enc->frame_size * AC3_CHANNELS, sizeof(int16_t));
    if (enc->frame == NULL || enc->packet == NULL || enc->pending == NULL) {
        goto error;
    }
    enc->frame->nb_samples = enc->frame_size;
    enc->frame->format = fmt;
    enc->frame->sample_rate = sample_rate;
    av_channel_layout_copy(&enc->frame->ch_layout, &enc->ctx->ch_layout);
    if (av_frame_get_buffer(enc->frame, 0) < 0) {
        goto error;
    }
    commons_log_info("AC3", "Encoder %s ready: %d Hz, %d kbps, %d samples/frame, sample format %d", codec->name,
                     sample_rate, bitrate / 1000, enc->frame_size, fmt);
    return enc;

    error:
    ac3_encoder_destroy(enc);
    return NULL;
}

static void drain_packets(ac3_encoder_t *enc) {
    while (avcodec_receive_packet(enc->ctx, enc->packet) == 0) {
        enc->cb(enc->packet->data, (size_t) enc->packet->size, enc->userdata);
        av_packet_unref(enc->packet);
    }
}

static int encode_pending(ac3_encoder_t *enc) {
    if (av_frame_make_writable(enc->frame) < 0) {
        return -1;
    }
    const int n = enc->frame_size;
    for (int ch = 0; ch < AC3_CHANNELS; ch++) {
        const int16_t *src = enc->pending + ch;
        switch (enc->ctx->sample_fmt) {
            case AV_SAMPLE_FMT_S16P: {
                int16_t *dst = (int16_t *) enc->frame->data[ch];
                for (int i = 0; i < n; i++) dst[i] = src[i * AC3_CHANNELS];
                break;
            }
            case AV_SAMPLE_FMT_S32P: {
                int32_t *dst = (int32_t *) enc->frame->data[ch];
                for (int i = 0; i < n; i++) dst[i] = (int32_t) src[i * AC3_CHANNELS] * 65536;
                break;
            }
            case AV_SAMPLE_FMT_FLTP: {
                float *dst = (float *) enc->frame->data[ch];
                for (int i = 0; i < n; i++) dst[i] = (float) src[i * AC3_CHANNELS] / 32768.0f;
                break;
            }
            default:
                return -1;
        }
    }
    int rc = avcodec_send_frame(enc->ctx, enc->frame);
    if (rc < 0) {
        commons_log_warn("AC3", "avcodec_send_frame failed: %d", rc);
        return rc;
    }
    drain_packets(enc);
    return 0;
}

int ac3_encoder_feed(ac3_encoder_t *enc, const int16_t *pcm, int samples_per_channel) {
    if (enc == NULL || pcm == NULL) {
        return -1;
    }
    int offset = 0;
    while (offset < samples_per_channel) {
        int space = enc->frame_size - enc->pending_samples;
        int take = samples_per_channel - offset < space ? samples_per_channel - offset : space;
        for (int i = 0; i < take; i++) {
            const int16_t *in = pcm + (size_t) (offset + i) * AC3_CHANNELS;
            int16_t *out = enc->pending + (size_t) (enc->pending_samples + i) * AC3_CHANNELS;
            for (int ch = 0; ch < AC3_CHANNELS; ch++) {
                out[ch] = in[enc->channel_map[ch]];
            }
        }
        enc->pending_samples += take;
        offset += take;
        if (enc->pending_samples == enc->frame_size) {
            enc->pending_samples = 0;
            if (encode_pending(enc) < 0) {
                return -1;
            }
        }
    }
    return 0;
}

void ac3_encoder_destroy(ac3_encoder_t *enc) {
    if (enc == NULL) {
        return;
    }
    av_packet_free(&enc->packet);
    av_frame_free(&enc->frame);
    avcodec_free_context(&enc->ctx);
    free(enc->pending);
    free(enc);
}
