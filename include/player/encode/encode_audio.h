#pragma once

#include "log/log.h"

extern "C"
{
#include <libavutil/log.h>
#include <libavutil/opt.h>
#include <libavutil/samplefmt.h>
#include <libavcodec/avcodec.h>
}

namespace wyan
{
    namespace audio
    {
        class EncodeAudio
        {
        public:
            EncodeAudio() = default;
            ~EncodeAudio() = default;
            int encode_audio(const std::string &dst_media_file, const std::string &code_name);

        private:
        };
    }
}