#pragma once

#include "live/PlayerUser.h"
#include "live/User.h"
#include "config/AppInfo.h"
#include "live/Stream.h"
#include <string>
#include <unordered_map>
#include <mutex>
#include <atomic>

namespace wyan
{
    namespace live
    {

        using namespace wyan::live;
        using namespace wyan::config;
        
        using PlayerUserPtr = std::shared_ptr<PlayerUser>;
        using UserPtr = std::shared_ptr<User>;

        class Session : public std::enable_shared_from_this<Session>
        {
        public:
            explicit Session(const std::string &session_name);

            int32_t ReadyTime() const;
            int64_t SinceStart() const;
            bool IsTimeout();

            UserPtr CreatePublishUser(const ConnectionPtr &conn, const std::string &session_name, const std::string &param, UserType type);
            UserPtr CreatePlayerUser(const ConnectionPtr &conn, const std::string &session_name, const std::string &param, UserType type);

            void CloseUser(const UserPtr &user);
            void ActiveAllPlayers();
            void AddPlayer(const PlayerUserPtr &user);
            void SetPublisher(UserPtr &user);

            StreamStr GetStream();
            const std::string &SessionName() const;
            void SetAppInfo(AppInfoPtr &ptr);
            AppInfoPtr &GetAppInfo();
            bool IsPublishing() const;
            void Clear();

        private:
            void CloseUserNoLock(const UserPtr &user);
            std::string session_name_;
            std::unordered_set<PlayerUserPtr> players_;
            AppInfoPtr app_info_;
            StreamStr stream_;
            UserPtr publisher_;
            std::mutex lock_;
            std::atomic<int64_t> player_live_time_;
        };
    }
}