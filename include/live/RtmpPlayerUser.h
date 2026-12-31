#pragma once

#include "live/PlayerUser.h"
#include "live/User.h"

namespace wyan
{
    namespace live
    {
        class RtmpPlayerUser: public PlayerUser
        {
            public:
                explicit RtmpPlayerUser(const ConnectionPtr &ptr, const StreamStr &stream, const SessionPtr &s);

                bool PostFrames();
                UserType GetUserType() const;
            private:
                using User::SetUserType;

                bool PushFrame(PacketPtr &packet, bool is_header);
                bool PushFrame(std::vector<PacketPtr> &list);
        };
    }
}