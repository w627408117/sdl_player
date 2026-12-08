#include "player/remux/remux.h"

using namespace wyan::remux;

int Remux::remux(const std::string& src_media_file, const std::string& dst_media_file)
{
    av_log_set_level(AV_LOG_DEBUG);

    int ret_status = 0;
    int *stream_map = nullptr;
    int stream_idx = 0;

    AVFormatContext *input_format_context = nullptr;
    AVFormatContext *output_format_context = nullptr;
    AVPacket av_packet;

    int ret = avformat_open_input(&input_format_context, src_media_file.c_str(), nullptr, nullptr);
    if (ret < 0)
    {
        char buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_strerror(ret, buffer, sizeof(buffer));
        LOGD("Remux", "open av format error msg: %s, src file path: %s", buffer, src_media_file.c_str());
        ret_status = -1;
        goto _CLEAR_RES;
    }

    ret = avformat_alloc_output_context2(&output_format_context, nullptr, nullptr, dst_media_file.c_str());
    if (ret < 0)
    {
        char buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_strerror(ret, buffer, sizeof(buffer));
        LOGD("Remux", "open av format error msg: %s, src file path: %s", buffer, src_media_file.c_str());
        ret_status = -1;
        goto _CLEAR_RES;
    }

    stream_map = (int *)av_calloc(input_format_context->nb_streams, sizeof(int));
    if (stream_map == nullptr)
    {
        LOGD("Remux", "av calloc failed");
        goto _CLEAR_RES;
    }

    for (int i = 0; i < input_format_context->nb_streams; i++)
    {
        AVStream *output_stream = nullptr;
        AVStream *input_stream = input_format_context->streams[i];
        AVCodecParameters *input_codec_parameters = input_stream->codecpar;
        if (input_codec_parameters->codec_type != AVMEDIA_TYPE_AUDIO && input_codec_parameters->codec_type != AVMEDIA_TYPE_VIDEO && input_codec_parameters->codec_type != AVMEDIA_TYPE_SUBTITLE)
        {
            stream_map[i] = -1;
            continue;
        }
        stream_map[i] = stream_idx++;

        output_stream = avformat_new_stream(output_format_context, nullptr);
        if (output_stream == nullptr)
        {
            LOGD("Remux", "output stream alloc falied");
            goto _CLEAR_RES;
        }

        avcodec_parameters_copy(output_stream->codecpar, input_stream->codecpar);
        output_stream->codecpar->codec_tag = 0;
    }

    ret = avio_open2(&output_format_context->pb, dst_media_file.c_str(), AVIO_FLAG_WRITE, nullptr, nullptr);
    if (ret < 0)
    {
        char buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_strerror(ret, buffer, sizeof(buffer));
        goto _CLEAR_RES;
    }

    ret = avformat_write_header(output_format_context, NULL);
    if (ret < 0)
    {
        char buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_strerror(ret, buffer, sizeof(buffer));
        goto _CLEAR_RES;
    }

    while (av_read_frame(input_format_context, &av_packet) >= 0)
    {
        AVStream *inStream, *outStream;

        inStream = input_format_context->streams[av_packet.stream_index];
        if (stream_map[av_packet.stream_index] < 0)
        {
            av_packet_unref(&av_packet);
            continue;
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

    if (input_format_context != nullptr)
    {
        avformat_free_context(input_format_context);
        input_format_context = nullptr;
    }

    if (output_format_context->pb != nullptr)
    {
        avio_close(output_format_context->pb);
    }

    if (output_format_context != nullptr)
    {
        avformat_free_context(output_format_context);
        output_format_context = nullptr;
    }

    if (stream_map != nullptr)
    {
        av_free(stream_map);
    }

    if (ret_status == 0)
    {
        LOGD("Remux", "Remux success");
    }

    return ret_status;
}