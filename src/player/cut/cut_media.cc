#include "player/cut/cut_media.h"

using namespace wyan::cut;

int CutMedia::cut_media(std::string src_media, std::string dst_media, const double start_time, const double end_time) {
    int ret = -1;
    int idx = -1;
    int *stream_map = nullptr;
    int i = 0;

    int ret_status = 0;
    
    double start_time_local = start_time;
    double end_time_local = end_time;

    int64_t *dts_start_time = nullptr;
    int64_t *pts_start_time = nullptr;

    AVFormatContext *output_format_context = nullptr;
    AVFormatContext *input_format_context = nullptr;
    AVOutputFormat *av_output_format = nullptr;

    AVPacket av_packet;

    av_log_set_level(AV_LOG_DEBUG);
    
    ret = avformat_open_input(&input_format_context, src_media.c_str(), nullptr, nullptr);
    if(ret < 0) {
        char buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_strerror(ret, buffer, sizeof(buffer));
        goto _CLEAR_RES;
    }

    ret = avformat_alloc_output_context2(&output_format_context, nullptr, nullptr, dst_media.c_str());
    if(ret < 0) {
        char buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_strerror(ret, buffer, sizeof(buffer));
        goto _CLEAR_RES;
    }

    

_CLEAR_RES:
    return ret_status;
}