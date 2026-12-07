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

int Demuxer::extract_video(const std::string &save_video_data_file_path)
{
    LOGD("Demuxer", "extract_video");
    if (av_format_context_ == nullptr)
    {
        LOGD("Demuxer", "open media file failed");
        return -1;
    }
    int video_file_fd = open(save_video_data_file_path.c_str(), O_CREAT | O_RDONLY | O_WRONLY | O_APPEND, 0664);
    if (video_file_fd < 0)
    {
        LOGD("Demuxer", "open video data filed, erro msg: %s", strerror(errno));
        return -1;
    }

    int video_index = av_find_best_stream(av_format_context_, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (video_index < 0)
    {
        LOGD("Demuxer", "find video index error");
        return -1;
    }

    AVStream *video_stream = av_format_context_->streams[video_index];
    AVCodecParameters *avCodecParameters = video_stream->codecpar;
    const AVCodec *avCodec = avcodec_find_decoder(avCodecParameters->codec_id);
    if (avCodec == nullptr)
    {
        LOGD("Demuxer", "avCodec error");
        return -1;
    }

    AVCodecContext *avCodecContext = avcodec_alloc_context3(avCodec);
    if (avCodecContext == nullptr)
    {
        LOGD("Demuxer", "avCodecContext error");
        return -1;
    }

    int ret = avcodec_parameters_to_context(avCodecContext, avCodecParameters);
    if (ret < 0)
    {
        char err_buffer[AV_ERROR_MAX_STRING_SIZE];
        av_strerror(ret, err_buffer, sizeof(err_buffer));
        LOGD("Demuxer", "avcodec_parameters_to_context error: %s,  error code: %d", err_buffer, ret);
        return -1;
    }

    avCodecContext->thread_count = 0;
    ret = avcodec_open2(avCodecContext, avCodec, nullptr);
    if (ret < 0)
    {
        char err_buffer[AV_ERROR_MAX_STRING_SIZE];
        av_strerror(ret, err_buffer, sizeof(err_buffer));
        LOGD("Demuxer", "avcodec_open2 error: %s,  error code: %d", err_buffer, ret);
        return -1;
    }

    LOGD("Demuxer", "get video codec name : %s", avCodec->name);

    AVPacket *av_packet = av_packet_alloc();
    AVFrame *av_frame = av_frame_alloc();
    if (!av_packet || !av_frame)
    {
        LOGD("Demuxer", "alloc packet or frame failed");
        return -1;
    }

    while (av_read_frame(av_format_context_, av_packet) >= 0)
    {
        if (av_packet->stream_index == video_index)
        {
            int ret = avcodec_send_packet(avCodecContext, av_packet);
            if (ret < 0 && ret != AVERROR(EAGAIN) && ret != AVERROR_EOF)
            {
                LOGD("Demuxer", "avcodec_send_packet error");
                break;
            }

            while (true)
            {
                ret = avcodec_receive_frame(avCodecContext, av_frame);
                if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF)
                {
                    break;
                }
                else if (ret < 0)
                {
                    LOGD("Demuxer", "avcodec_receive_frame error");
                    break;
                }

                LOGD("Demuxer", "decode frame success, pts: %lld, format: %d", av_frame->pts, av_frame->format);
                int y_size = av_frame->width * av_frame->height;
                int uv_size = y_size / 4;
                for (int i = 0; i < av_frame->height; i++)
                {
                    write(video_file_fd, av_frame->data[0] + i * av_frame->linesize[0], av_frame->width);
                }
                for (int i = 0; i < av_frame->height / 2; i++)
                {
                    write(video_file_fd, av_frame->data[1] + i * av_frame->linesize[1], av_frame->width / 2);
                }

                for (int i = 0; i < av_frame->height / 2; i++)
                {
                    write(video_file_fd, av_frame->data[2] + i * av_frame->linesize[2], av_frame->width / 2);
                }

                av_frame_unref(av_frame);
            }
        }

        av_packet_unref(av_packet);
    }

    av_packet_free(&av_packet);
    av_frame_free(&av_frame);
    avcodec_free_context(&avCodecContext);
    close(video_file_fd); // 别忘了关闭 Linux 文件描述符
    return 0;
}

int Demuxer::extract_audio(const std::string &save_audio_data_file_path)
{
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
    if (audio_output_format == nullptr)
    {
        LOGD("Demuxer", "audio_output_format is null");
        avformat_free_context(audio_output_format_context);
        audio_output_format_context = nullptr;
        audio_output_format = nullptr;
        return -1;
    }

    audio_output_format_context->oformat = audio_output_format;

    AVStream *audio_out_put_stream = avformat_new_stream(audio_output_format_context, nullptr);
    avcodec_parameters_copy(audio_out_put_stream->codecpar, audio_av_stream->codecpar);
    audio_out_put_stream->codecpar->codec_tag = 0;
    std::string save_out_put_audio_file_pre = "../local_log/";
    std::string save_out_put_audio_file = save_out_put_audio_file_pre.append(audio_out_put_file);
    int ret = avio_open2(&audio_output_format_context->pb, save_out_put_audio_file.c_str(), AVIO_FLAG_WRITE, nullptr, nullptr);
    if (ret < 0)
    {
        char error_buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_strerror(ret, error_buffer, sizeof(error_buffer));
        LOGD("Demuxer", "avio io open error: %s", error_buffer);

        avformat_free_context(audio_output_format_context);
        audio_output_format_context = nullptr;
        audio_output_format = nullptr;
        return -1;
    }

    ret = avformat_write_header(audio_output_format_context, nullptr);
    if (ret < 0)
    {

        char error_buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_strerror(ret, error_buffer, sizeof(error_buffer));
        LOGD("Demuxer", "avformat write header error %s", error_buffer);

        avformat_free_context(audio_output_format_context);
        audio_output_format_context = nullptr;
        audio_output_format = nullptr;
        if (audio_output_format_context->pb != nullptr)
        {
            avio_close(audio_output_format_context->pb);
        }
        return -1;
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

    LOGD("Demuxer", "extract_audio_success");
    if (audio_output_format_context->pb != nullptr)
    {
        avio_close(audio_output_format_context->pb);
    }
    avformat_free_context(audio_output_format_context);
    audio_output_format_context = nullptr;
    audio_output_format = nullptr;

    return 0;
}
