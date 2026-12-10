#pragma once

#include "log/log.h"
#include <SDL2/SDL.h>

extern "C"
{
#include <libavutil/avutil.h>
#include <libavutil/fifo.h>
#include <libavutil/time.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>
#include <libswresample/swresample.h>
}

namespace wyan
{
    namespace player
    {
        class WyanPlayer
        {
        public:
            WyanPlayer() = default;
            ~WyanPlayer() = default;

            int play(const std::string &file_path);

        private:
        };
    }
}