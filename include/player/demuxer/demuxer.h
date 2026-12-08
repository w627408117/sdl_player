#pragma once
#include "log/log.h"
#include <string>

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
#include <libavutil/opt.h>
#include "ffmpeg/ffmpeg_headers/libavcodec/bsf.h"
}

namespace wyan
{
    namespace demuxer
    {
        class Demuxer
        {
        public:
            Demuxer(const std::string &media_file_path);
            ~Demuxer();

            int extract_audio();
            int extract_video();

        private:
            AVFormatContext *av_format_context_ = nullptr;
        };
    }
}