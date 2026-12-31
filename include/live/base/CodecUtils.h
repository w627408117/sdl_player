#pragma once

#include "mmedia/base/Packet.h"

namespace wyan
{
    namespace live
    {
        using namespace wyan::packet;

        class CodecUtils
        {
            public:
                static bool IsCodecHeader(const PacketPtr &packet);
                static bool IsKeyFrame(const PacketPtr &packet);
        };
    }
}
