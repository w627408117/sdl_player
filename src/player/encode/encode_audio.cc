#include "player/encode/encode_audio.h"

using namespace wyan::audio;

static int select_best_sample_rate(AVCodec *av_codec)
{
    const int *p;
    int best_samplerate = 0;

    if (!av_codec->supported_samplerates)
    {
        return 44100;
    }

    p = av_codec->supported_samplerates;
    while (*p)
    {
        if (!best_samplerate || abs(44100 - *p) < abs(44100 - best_samplerate))
        {
            best_samplerate = *p;
        }
        p++;
    }

    return best_samplerate;
}

static int check_sample_fmt(const AVCodec *codec, enum AVSampleFormat sample_format)
{
    const enum AVSampleFormat *p = codec->sample_fmts;

    while (*p != AV_SAMPLE_FMT_NONE)
    {
        if (*p == sample_format)
        {
            return 1;
        }
        p++;
    }

    return 0;
}

static int encode(AVCodecContext *ctx, AVFrame *frame, AVPacket *pkt, FILE *out)
{
    int ret = -1;
    int ret_status = 0;
    ret = avcodec_send_frame(ctx, frame);
    if (ret < 0)
    {
        char buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_strerror(ret, buffer, sizeof(buffer));
        LOGD("encodec audio", "Failed to send frame to encoder: %s", buffer);
        ret_status = -1;
        goto _END;
    }

    while (ret >= 0)
    {
        ret = avcodec_receive_packet(ctx, pkt);
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF)
        {
            return 0;
        }
        else if (ret < 0)
        {
            return -1;
        }
        fwrite(pkt->data, 1, pkt->size, out);
        av_packet_unref(pkt);
    }
_END:
    return ret_status;
}

int EncodeAudio::encode_audio(const std::string &dst_media_file, const std::string &code_name)
{
    int ret = -1;
    FILE *f = nullptr;
    int ret_status = -1;

    AVCodec *codec = nullptr;
    AVCodecContext *av_codec_context = nullptr;

    AVFrame *frame = nullptr;
    AVPacket *packet = nullptr;

    uint16_t *samples = nullptr;

    float *left = nullptr;
    float *right = nullptr;

    double t = 0;
    double tincr = 0;

    av_log_set_level(AV_LOG_DEBUG);

    codec = avcodec_find_encoder_by_name(code_name.c_str());
    if (codec == nullptr)
    {
        LOGD("encode_audio", "alloc avcodec failed");
        ret_status = -1;
        goto _CLEAR_RES;
    }

    av_codec_context = avcodec_alloc_context3(codec);
    av_codec_context->bit_rate = 64000;
    av_codec_context->sample_fmt = AV_SAMPLE_FMT_FLTP;

    if (!check_sample_fmt(codec, av_codec_context->sample_fmt))
    {
        LOGD("encode_audio", "not support sample fmt");
        ret_status = -1;
        goto _CLEAR_RES;
    }

    av_codec_context->sample_rate = select_best_sample_rate(codec);
    av_codec_context->channel_layout = AV_CH_LAYOUT_STEREO;

    ret = avcodec_open2(av_codec_context, codec, NULL);
    if (ret < 0)
    {
        char buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_strerror(ret, buffer, sizeof(buffer));
        LOGD("encodec audio", "codec context falied msg: %s", buffer);
        ret_status = -1;
        goto _CLEAR_RES;
    }

    f = fopen(dst_media_file.c_str(), "wb");
    if (!f)
    {
        LOGD("encodec audio", "open file failed");
        ret_status = -1;
        goto _CLEAR_RES;
    }

    frame = av_frame_alloc();
    if (!frame)
    {
        LOGD("encodec audio", "open frame failed");
        ret_status = -1;
        goto _CLEAR_RES;
    }

    frame->nb_samples = av_codec_context->frame_size;
    frame->format = av_codec_context->sample_fmt;
    frame->channel_layout = av_codec_context->channel_layout;
    frame->sample_rate = av_codec_context->sample_rate;
    ret = av_frame_get_buffer(frame, 0);
    if (ret < 0)
    {
        char buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_strerror(ret, buffer, sizeof(buffer));
        LOGD("encodec audio", "av_frame_get_buffer falied msg: %s", buffer);
        ret_status = -1;
        goto _CLEAR_RES;
    }

    packet = av_packet_alloc();
    if (!packet)
    {
        LOGD("encodec audio", "alloc packet falied");
        ret_status = -1;
        goto _CLEAR_RES;
    }

    tincr = 2 * M_PI * 440.0 / av_codec_context->sample_rate;

    for (int i = 0; i < 200; i++)
    {
        ret = av_frame_make_writable(frame);
        if (ret < 0)
        {
            LOGD("encodec audio", "Could not allocate space!");
            ret_status = -1;
            goto _CLEAR_RES;
        }

        float *left = (float *)frame->data[0];
        float *right = (float *)frame->data[1];

        for (int j = 0; j < frame->nb_samples; j++)
        {
            float sample = sin(t) * 0.5f;

            left[j] = sample;
            right[j] = sample;

            t += tincr;
        }
        encode(av_codec_context, frame, packet, f);
    }
    encode(av_codec_context, NULL, packet, f);

_CLEAR_RES:

    if (av_codec_context)
    {
        avcodec_free_context(&av_codec_context);
    }

    if (frame)
    {
        av_frame_free(&frame);
    }

    if (packet)
    {
        av_packet_free(&packet);
    }

    if (f)
    {
        fclose(f);
    }

    return ret_status;
}