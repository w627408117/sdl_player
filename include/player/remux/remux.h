#pragma once

#include "log/log.h"

extern "C"
{
#include <libavutil/log.h>
#include <libavutil/avutil.h>
#include <libavformat/avformat.h>
}

namespace wyan
{
    namespace remux
    {
        class Remux
        {
        public:
            Remux() = default;
            ~Remux() = default;

            int remux(std::string src_media_file, std::string dst_media_file);
        };
    }
}