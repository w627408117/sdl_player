#include "player/demuxer/demuxer.h"
#include <unistd.h>
#include <fcntl.h>

using namespace wyan::demuxer;

Demuxer::Demuxer(const std::string &media_file_path)
{
    int ret = avformat_open_input(&av_format_context_, media_file_path.c_str(), nullptr, nullptr);
    if (ret < 0)
    {
        char err_buffer[AV_ERROR_MAX_STRING_SIZE];
        av_strerror(ret, err_buffer, sizeof(err_buffer));
        LOGD("Demuxer", "open media file error, error info: %s,  error code: %d", err_buffer, ret);
    }
    LOGD("Profile", "open media file success");
}

Demuxer::~Demuxer()
{
    if (av_format_context_ != nullptr)
    {
        avformat_close_input(&av_format_context_);
        av_format_context_ = nullptr;
    }
}

int Demuxer::extract_video()
{
    LOGD("Demuxer", "extract_video");
    int extract_status = 0;
    if (av_format_context_ == nullptr)
    {
        LOGD("Demuxer", "open media file failed");
        return -1;
    }

    int video_index = av_find_best_stream(av_format_context_, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (video_index < 0)
    {
        LOGD("Demuxer", "find video index error");
        return -1;
    }

    AVStream *video_input_stream = av_format_context_->streams[video_index];
    const char *avcodec_name = avcodec_get_name(video_input_stream->codecpar->codec_id);
    LOGD("Demuxer", "avcodec_name %s", avcodec_name);
    std::string video_pre_str = "output.";
    std::string video_out_put_file = video_pre_str.append(avcodec_name);
    AVOutputFormat *av_output_format = nullptr;
    AVFormatContext *output_format_context = avformat_alloc_context();
    if (output_format_context == nullptr)
    {
        LOGD("Demuxer", "av format context alloc fail");
        extract_status = -1;
        goto _CLEAR_RES;
    }

    av_output_format = av_guess_format(nullptr, video_out_put_file.c_str(), nullptr);
    if(av_output_format == nullptr) {
        LOGD("Demuxer", "av_output_format == nullptr");
    } else {
        LOGD("Demuxer", "av_output_format %s", av_output_format->name);
    }

_CLEAR_RES:
    return extract_status;
}

int Demuxer::extract_audio()
{
    int extract_status = 0;
    LOGD("Demuxer", "extract_audio");
    if (av_format_context_ == nullptr)
    {
        LOGD("Demuxer", "open media file failed");
        return -1;
    }

    int audio_index = av_find_best_stream(av_format_context_, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (audio_index < 0)
    {
        LOGD("Demuxer", "find audio index error");
        return -1;
    }

    AVStream *audio_av_stream = av_format_context_->streams[audio_index];
    const char *audio_code_name = avcodec_get_name(audio_av_stream->codecpar->codec_id);
    AVFormatContext *audio_output_format_context = avformat_alloc_context();
    LOGD("Demuxer", "audio_code_name: %s", audio_code_name);
    std::string audio_pre_str = "output.";
    std::string audio_out_put_file = audio_pre_str.append(audio_code_name);
    AVOutputFormat *audio_output_format = av_guess_format(nullptr, audio_out_put_file.c_str(), nullptr);
    std::string save_out_put_audio_file_pre = "../local_log/";
    std::string save_out_put_audio_file = save_out_put_audio_file_pre.append(audio_out_put_file);
    AVStream *audio_out_put_stream = nullptr;
    int ret = 0;

    if (audio_output_format == nullptr)
    {
        LOGD("Demuxer", "audio_output_format is null");
        extract_status = -1;
        // 可以再想想 为什么goto这块有问题呢
        goto _CLEAR_RES;
    }

    audio_output_format_context->oformat = audio_output_format;

    audio_out_put_stream = avformat_new_stream(audio_output_format_context, nullptr);
    avcodec_parameters_copy(audio_out_put_stream->codecpar, audio_av_stream->codecpar);
    audio_out_put_stream->codecpar->codec_tag = 0;

    ret = avio_open2(&audio_output_format_context->pb, save_out_put_audio_file.c_str(), AVIO_FLAG_WRITE, nullptr, nullptr);
    if (ret < 0)
    {
        char error_buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_strerror(ret, error_buffer, sizeof(error_buffer));
        LOGD("Demuxer", "avio io open error: %s", error_buffer);

        extract_status = -1;
        goto _CLEAR_RES;
    }

    ret = avformat_write_header(audio_output_format_context, nullptr);
    if (ret < 0)
    {

        char error_buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_strerror(ret, error_buffer, sizeof(error_buffer));
        LOGD("Demuxer", "avformat write header error %s", error_buffer);
        extract_status = -1;
        goto _CLEAR_RES;
    }

    AVPacket av_packet;
    while (av_read_frame(av_format_context_, &av_packet) >= 0)
    {
        if (av_packet.stream_index == audio_index)
        {
            av_packet.pts = av_rescale_q_rnd(av_packet.pts, audio_av_stream->time_base, audio_out_put_stream->time_base, static_cast<AVRounding>(AV_ROUND_NEAR_INF | AV_ROUND_PASS_MINMAX));
            av_packet.dts = av_packet.pts;
            av_packet.duration = av_rescale_q(av_packet.duration, audio_av_stream->time_base, audio_out_put_stream->time_base);
            av_packet.stream_index = 0;
            av_packet.pos = -1;
            av_interleaved_write_frame(audio_output_format_context, &av_packet);
        }
        av_packet_unref(&av_packet);
    }
    av_write_trailer(audio_output_format_context);

_CLEAR_RES:
    LOGD("Demuxer", "extract_audio_success");
    if (audio_output_format_context->pb != nullptr)
    {
        avio_close(audio_output_format_context->pb);
    }
    avformat_free_context(audio_output_format_context);
    audio_output_format_context = nullptr;
    audio_output_format = nullptr;
    return extract_status;
}
