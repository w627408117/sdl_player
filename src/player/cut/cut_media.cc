#include "player/cut/cut_media.h"

using namespace wyan::cut;

int CutMedia::cut_media(std::string src_media, std::string dst_media, const double start_time, const double end_time)
{
    int ret = -1;
    int idx = -1;
    int *stream_map = nullptr;
    int stream_idx = 0;
    int i = 0;

    int ret_status = 0;

    int64_t *dts_start_time = nullptr;
    int64_t *pts_start_time = nullptr;

    AVFormatContext *output_format_context = nullptr;
    AVFormatContext *input_format_context = nullptr;

    AVPacket av_packet;

    av_log_set_level(AV_LOG_DEBUG);

    ret = avformat_open_input(&input_format_context, src_media.c_str(), nullptr, nullptr);
    if (ret < 0)
    {
        char buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_strerror(ret, buffer, sizeof(buffer));
        LOGD("cut", "open failed msg: %s", buffer);
        goto _CLEAR_RES;
    }

    ret = avformat_alloc_output_context2(&output_format_context, nullptr, nullptr, dst_media.c_str());
    if (ret < 0)
    {
        char buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_strerror(ret, buffer, sizeof(buffer));
        LOGD("cut", "alloc format failed: %s", buffer);
        goto _CLEAR_RES;
    }

    stream_map = (int *)av_calloc(input_format_context->nb_streams, sizeof(int));
    if (stream_map == nullptr)
    {
        LOGD("cut", "stream_map is null");
        goto _CLEAR_RES;
    }

    for (i = 0; i < input_format_context->nb_streams; i++)
    {
        AVStream *outStream = NULL;
        AVStream *inStream = input_format_context->streams[i];
        AVCodecParameters *inCodecPar = inStream->codecpar;
        if (inCodecPar->codec_type != AVMEDIA_TYPE_AUDIO &&
            inCodecPar->codec_type != AVMEDIA_TYPE_VIDEO &&
            inCodecPar->codec_type != AVMEDIA_TYPE_SUBTITLE)
        {
            stream_map[i] = -1;
            continue;
        }

        stream_map[i] = stream_idx++;

        outStream = avformat_new_stream(output_format_context, NULL);
        if (!outStream)
        {
            LOGD("cut", "outStream is null");
            goto _CLEAR_RES;
        }

        avcodec_parameters_copy(outStream->codecpar, inStream->codecpar);
        outStream->codecpar->codec_tag = 0;
    }

    ret = avio_open2(&output_format_context->pb, dst_media.c_str(), AVIO_FLAG_WRITE, NULL, NULL);
    if (ret < 0)
    {
        char buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_strerror(ret, buffer, sizeof(buffer));
        LOGD("cut", "avio_open2 failed: %s", buffer);
        goto _CLEAR_RES;
    }

    ret = avformat_write_header(output_format_context, NULL);
    if (ret < 0)
    {
        char buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_strerror(ret, buffer, sizeof(buffer));
        LOGD("cut", "write header failed: %s", buffer);
        goto _CLEAR_RES;
    }

    ret = av_seek_frame(input_format_context, -1, start_time * AV_TIME_BASE, AVSEEK_FLAG_BACKWARD);
    if (ret < 0)
    {
        char buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_strerror(ret, buffer, sizeof(buffer));
        LOGD("cut", "av_seek_frame failed: %s", buffer);
        goto _CLEAR_RES;
    }

    dts_start_time = (int64_t *)av_calloc(input_format_context->nb_streams, sizeof(int64_t));
    for (int t = 0; t < input_format_context->nb_streams; t++)
    {
        dts_start_time[t] = -1;
    }
    pts_start_time = (int64_t *)av_calloc(input_format_context->nb_streams, sizeof(int64_t));
    for (int t = 0; t < input_format_context->nb_streams; t++)
    {
        pts_start_time[t] = -1;
    }

    while (av_read_frame(input_format_context, &av_packet) >= 0)
    {
        AVStream *inStream, *outStream;

        if (dts_start_time[av_packet.stream_index] == -1 && av_packet.dts >= 0)
        {
            dts_start_time[av_packet.stream_index] = av_packet.dts;
        }

        if (pts_start_time[av_packet.stream_index] == -1 && av_packet.pts >= 0)
        {
            pts_start_time[av_packet.stream_index] = av_packet.pts;
        }

        inStream = input_format_context->streams[av_packet.stream_index];

        if (av_q2d(inStream->time_base) * av_packet.pts > end_time)
        {
            LOGD("cut", "success");
            break;
        }
        if (stream_map[av_packet.stream_index] < 0)
        {
            av_packet_unref(&av_packet);
            continue;
        }

        av_packet.pts = av_packet.pts - pts_start_time[av_packet.stream_index];
        av_packet.dts = av_packet.dts - dts_start_time[av_packet.stream_index];

        if (av_packet.dts > av_packet.pts)
        {
            av_packet.pts = av_packet.dts;
        }

        av_packet.stream_index = stream_map[av_packet.stream_index];

        outStream = output_format_context->streams[av_packet.stream_index];
        av_packet_rescale_ts(&av_packet, inStream->time_base, outStream->time_base);

        av_packet.pos = -1;
        av_interleaved_write_frame(output_format_context, &av_packet);
        av_packet_unref(&av_packet);
    }

    av_write_trailer(output_format_context);

_CLEAR_RES:
    if (input_format_context)
    {
        avformat_close_input(&input_format_context);
        input_format_context = NULL;
    }
    if (output_format_context->pb)
    {
        avio_close(output_format_context->pb);
    }

    if (output_format_context)
    {
        avformat_free_context(output_format_context);
        output_format_context = NULL;
    }

    if (stream_map)
    {
        av_free(stream_map);
    }

    if (dts_start_time)
    {
        av_free(dts_start_time);
    }

    if (pts_start_time)
    {
        av_free(pts_start_time);
    }
    return ret_status;
}