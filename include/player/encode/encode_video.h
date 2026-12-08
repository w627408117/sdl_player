#pragma once

#include "log/log.h"

extern "C"
{
#include <libavutil/log.h>
#include <libavutil/opt.h>
#include <libavcodec/avcodec.h>
}

namespace wyan
{
    namespace encode
    {
        class EncodeVideo
        {
        public:
            EncodeVideo() = default;
            ~EncodeVideo() = default;

            int encode_video(const std::string& dst_media_file, const std::string& code_name);
        private:
        };
    }
}