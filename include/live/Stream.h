#pragma once

#include "live/base/TimeCorrector.h"
#include "live/GopMgr.h"
#include "live/CodecHeader.h"
#include "mmedia/base/Packet.h"
#include "live/PlayerUser.h"
#include "live/Session.h"
#include "live/User.h"
#include <string>
#include <memory>
#include <cstdint>
#include <atomic>
#include <vector>
#include <mutex>

namespace wyan
{
    namespace live
    {
        using namespace wyan::live;

        using UserPtr = std::shared_ptr<User>;
        using PlayerUserPtr = std::shared_ptr<PlayerUser>;

        class Session;

        class Stream
        {
            public:
            private:
        };
    }
}