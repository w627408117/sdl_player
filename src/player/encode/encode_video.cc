#include "player/encode/encode_video.h"

using namespace wyan::encode;

static int encode_v(AVCodecContext *ctx, AVFrame *frame, AVPacket *packet, FILE *out)
{
    int ret = -1;

    ret = avcodec_send_frame(ctx, frame);
    if (ret < 0)
    {
        LOGD("encode", "Failed to send Frame to encoder");
        return -1;
    }

    while (ret >= 0)
    {
        ret = avcodec_receive_packet(ctx, packet);
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF)
        {
            return 0;
        }
        else if (ret < 0)
        {
            return -1; // 退出tkyc
        }

        fwrite(packet->data, 1, packet->size, out);
        av_packet_unref(packet);
    }

    return 0;
}

int EncodeVideo::encode_video(const std::string &dst_media_file, const std::string &code_name)
{
    av_log_set_level(AV_LOG_DEBUG);

    int ret_status = 0;
    int ret = 0;

    AVCodec *codec = nullptr;
    AVCodecContext *av_codec_context = nullptr;
    FILE *f = nullptr;

    AVFrame *av_frame = nullptr;
    AVPacket *packet = nullptr;

    codec = avcodec_find_encoder_by_name(code_name.c_str());
    if (codec == nullptr)
    {
        LOGD("encode_video", "code_name is error");
        ret_status = -1;
        goto _CLEAR_RES;
    }

    av_codec_context = avcodec_alloc_context3(codec);
    if (av_codec_context == nullptr)
    {
        LOGD("encode_video", "av_codec_context error");
        ret_status = -1;
        goto _CLEAR_RES;
    }

    av_codec_context->width = 640;
    av_codec_context->height = 480;
    av_codec_context->bit_rate = 500000;

    av_codec_context->time_base = (AVRational){1, 25};
    av_codec_context->framerate = (AVRational){25, 1};

    av_codec_context->gop_size = 10;
    av_codec_context->max_b_frames = 1;
    av_codec_context->pix_fmt = AV_PIX_FMT_YUV420P;

    if (codec->id == AV_CODEC_ID_H264)
    {
        av_opt_set(av_codec_context->priv_data, "preset", "slow", 0);
    }

    ret = avcodec_open2(av_codec_context, codec, NULL);
    if (ret < 0)
    {
        char buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_strerror(ret, buffer, sizeof(buffer));
        LOGD("encode_video", "avcodec open error msg: %s", buffer);
        ret_status = -1;
        goto _CLEAR_RES;
    }

    f = fopen(dst_media_file.c_str(), "wb");
    if (f == nullptr)
    {
        LOGD("encode_video", "fopen error");
        ret_status = -1;
        goto _CLEAR_RES;
    }

    av_frame = av_frame_alloc();
    if (!av_frame)
    {
        LOGD("encode_video", "av frame alloc failed");
        ret_status = -1;
        goto _CLEAR_RES;
    }

    av_frame->width = av_codec_context->width;
    av_frame->height = av_codec_context->height;
    av_frame->format = av_codec_context->pix_fmt;

    ret = av_frame_get_buffer(av_frame, 0);
    if (ret < 0)
    {
        LOGD("encode_video", "av frame alloc failed");
        ret_status = -1;
        goto _CLEAR_RES;
    }

    packet = av_packet_alloc();
    if (packet == nullptr)
    {
        LOGD("encode_video", "av packet alloc error");
        ret_status = -1;
        goto _CLEAR_RES;
    }

    for (int i = 0; i < 25; i++)
    {
        ret = av_frame_make_writable(av_frame);
        if (ret < 0)
        {
            break;
        }

        // Y分量
        for (int y = 0; y < av_codec_context->height; y++)
        {
            for (int x = 0; x < av_codec_context->width; x++)
            {
                av_frame->data[0][y * av_frame->linesize[0] + x] = x + y + i * 3;
            }
        }

        // UV分量
        for (int y = 0; y < av_codec_context->height / 2; y++)
        {
            for (int x = 0; x < av_codec_context->width / 2; x++)
            {
                av_frame->data[1][y * av_frame->linesize[1] + x] = 128 + y + i * 2;
                av_frame->data[2][y * av_frame->linesize[2] + x] = 64 + x + i * 5;
            }
        }

        av_frame->pts = i;

        ret = encode_v(av_codec_context, av_frame, packet, f);
        if (ret == -1)
        {
            goto _CLEAR_RES;
        }
    }

    encode_v(av_codec_context, nullptr, packet, f);

_CLEAR_RES:

    if (av_codec_context == nullptr)
    {
        avcodec_free_context(&av_codec_context);
    }

    if (av_frame)
    {
        av_frame_free(&av_frame);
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