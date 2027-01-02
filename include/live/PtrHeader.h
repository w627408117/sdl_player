#pragma once
#include <memory>

namespace wyan
{
    namespace live
    {
        class PlayerUser;
        class User;
        class Stream;
        class Session;

        using PlayerUserPtr = std::shared_ptr<PlayerUser>;
        using UserPtr = std::shared_ptr<User>;
        using StreamPtr = std::shared_ptr<Stream>;
        using SessionPtr = std::shared_ptr<Session>;
    }
}