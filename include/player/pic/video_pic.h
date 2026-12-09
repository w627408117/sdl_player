#pragma once
#include "log/log.h"

extern "C"
{
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
}

namespace wyan
{
    namespace video_pic
    {
#define WORD uint16_t
#define DWORD uint32_t
#define LONG int32_t

#pragma pack(2)
        typedef struct tagBITMAPFILEHEADER
        {
            WORD bfType;
            DWORD bfSize;
            WORD bfReserved1;
            WORD bfReserved2;
            DWORD bfOffBits;
        } BITMAPFILEHEADER, *PBITMAPFILEHEADER;

        typedef struct tagBITMAPINFOHEADER
        {
            DWORD biSize;
            LONG biWidth;
            LONG biHeight;
            WORD biPlanes;
            WORD biBitCount;
            DWORD biCompression;
            DWORD biSizeImage;
            LONG biXPelsPerMeter;
            LONG biYPelsPerMeter;
            DWORD biClrUsed;
            DWORD biClrImportant;
        } BITMAPINFOHEADER, *PBITMAPINFOHEADER;


        class VideoPic {
            public:
                VideoPic() = default;
                ~VideoPic() = default;

                int save_picture(const std::string& src_media_file, const std::string& out_file);
            private:
        };
    }
}
