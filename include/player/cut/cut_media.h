#pragma once

#include "log/log.h"

extern "C"
{
#include <libavutil/log.h>
#include <libavutil/timestamp.h>
#include <libavutil/avutil.h>
#include <libavformat/avformat.h>
}

namespace wyan {
    namespace cut {
        class CutMedia {
            public:
                CutMedia() = default;
                ~CutMedia() = default;
                int cut_media(std::string src_media, std::string dst_media, const double start_time, const double end_time);
        };
    }
}