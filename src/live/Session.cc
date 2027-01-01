#include "live/Session.h"
#include "live/Stream.h"
#include "timer/TTime.h"
#include "config/AppInfo.h"
#include "live/base/LiveLog.h"
#include "utils/StringUtils.h"
#include "live/RtmpPlayerUser.h"

using namespace wyan::live;
using namespace wyan::config;
using namespace wyan::timer;
using namespace wyan::base;

namespace
{
    static UserPtr user_null;
}

Session::Session(const std::string &session_name) : session_name_(session_name)
{
    stream_ = std::make_shared<Stream>(*this, session_name);
    player_live_time_ = TTime::NowMs();
}

int32_t Session::ReadyTime() const
{
    return stream_->ReadyTime();
}

int64_t Session::SinceStart() const
{
    return stream_->SinceStart();
}

bool Session::IsTimeout()
{
    if (stream_->Timeout())
    {
        return true;
    }

    auto idle = TTime::NowMs() - player_live_time_;
    if (players_.empty() && idle > app_info_->stream_idle_time)
    {
        return true;
    }
    return false;
}

UserPtr Session::CreatePublishUser(const ConnectionPtr &conn, const std::string &session_name, const std::string &param, UserType type)
{
    if (session_name != session_name_)
    {
        LIVE_ERROR << "create pbulish user falied.Invalid session name: " << session_name;
        return user_null;
    }

    auto list = StringUtils::SplitString(session_name, "/");
    if (list.size() != 3)
    {
        LIVE_ERROR << "create publish user failed.Invalid session name: " << session_name;
        return user_null;
    }

    UserPtr user = std::make_shared<User>(conn, stream_, shared_from_this());
    user->SetAppInfo(app_info_);
    user->SetDomainName(list[0]);
    user->SetAppName(list[1]);
    user->SetStreamName(list[2]);
    user->SetParam(param);
    user->SetUserType(type);
    conn->SetContext(kUserContext, user);
    return user;
}

UserPtr Session::CreatePlayerUser(const ConnectionPtr &conn, const std::string &session_name, const std::string &param, UserType type)
{
    if(session_name != session_name_)
    {
        LIVE_ERROR << "create publis user failed.Invalid session name: " << session_name;
        return user_null;
    }

    auto list = StringUtils::SplitString(session_name, "/");
    if(list.size() != 3)
    {
        LIVE_ERROR << "create publish user failed.Invalid session name" << session_name;
        return user_null;
    }

    PlayerUserPtr user;
    if(type == UserType::kUserTypePlayerRtmp)
    {
        user = std::make_shared<RtmpPlayerUser>(conn, stream_, shared_from_this());
    }

    user->SetAppInfo(app_info_);
    user->SetDomainName(list[0]);
    user->SetAppName(list[1]);
    user->SetStreamName(list[2]);
    user->SetParam(param);
    user->SetUserType(type);

    conn->SetContext(kUserContext, user);
    return user;
}