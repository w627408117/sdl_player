#pragma once

#include "network/net/Connection.h"
#include "config/AppInfo.h"
#include "live/Stream.h"
#include <memory>
#include <cstdint>
#include <string>
#include <atomic>

namespace wyan
{
    namespace live
    {
        using namespace wyan::net;
        using namespace wyan::event;
        using namespace wyan::config;

        using AppInfoPtr = std::shared_ptr<AppInfo>;
        class Session;
        using SessionPtr = std::shared_ptr<Session>;

        enum class UserType
        {
            kUserTypePublishRtmp = 0,
            kUserTypePublishMpegts,
            kUserTypePublishPav,
            kUserTypePublishWebRtc,
            kUserTypePlayerPav,
            kUserTypePlayerHls,
            kUserTypePlayerRtmp,
            kUserTypePlayerWebRtc,
            kUserTypeUnknowed = 255,
        };

        enum class UserProtocol
        {
            kUserProtocolHttp = 0,
            kUserProtocolHttps,
            kUserProtocolQuic,
            kUserProtocolRtsp,
            kUserProtocolWebRTC,
            kUserProtoclUdp,
            kUserProtocolUnknowed = 255,
        };

        class Stream;
        using StreamPtr = std::shared_ptr<Stream>;

        class User : public std::enable_shared_from_this<User>
        {
        public:
            friend class Session;
            explicit User(const ConnectionPtr &ptr, const StreamPtr &stream, const SessionPtr &s);
            virtual ~User() = default;

            const std::string &DomainName() const;
            void SetDomainName(const std::string &domain);
            const std::string &AppName() const;
            void SetAppName(const std::string &domain);
            const std::string &StreamName() const;
            void SetStreamName(const std::string &domain);
            const std::string &Param() const;
            void SetParam(const std::string &domain);
            const AppInfoPtr &GetAppInfo() const;
            void SetAppInfo(const AppInfoPtr &info);
            virtual UserType GetUserType() const;
            void SetUserType(UserType t);
            virtual UserProtocol GetUserPortocol() const;
            void SetUserProtocol(UserProtocol p);

            void Close();
            ConnectionPtr GetConnection();
            uint64_t ElapsedTime();
            void Active();
            void Deactive();
            const std::string &UserId() const
            {
                return user_id_;
            }

            SessionPtr GetSession() const
            {
                return session_;
            }

            StreamPtr GetStream() const
            {
                return stream_;
            }

        protected:
            ConnectionPtr connection_;
            StreamPtr stream_;
            std::string domain_name_;
            std::string app_name_;
            std::string stream_name_;
            std::string param_;
            std::string user_id_;
            AppInfoPtr app_info_;
            int64_t start_timestamp_{0};
            UserType type_{UserType::kUserTypeUnknowed};
            UserProtocol protocol_{UserProtocol::kUserProtocolUnknowed};
            std::atomic_bool destroyed_{false};
            SessionPtr session_;
        };
    }
}
