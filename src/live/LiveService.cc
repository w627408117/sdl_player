#include "live/LiveService.h"
#include "singleton/Singleton.h"
#include "live/base/LiveLog.h"
#include "mmedia/rtmp/RtmpServer.h"
#include "utils/StringUtils.h"
#include "config/Config.h"
#include "live/Session.h"
#include "timer/TTime.h"
#include "live/Stream.h"

using namespace wyan::live;
using namespace wyan::config;
using namespace wyan::rtmp;
using namespace wyan::base;

namespace 
{
    static SessionPtr session_null;
}

SessionPtr LiveService::CreateSession(const std::string &session_name)
{
    std::lock_guard<std::mutex> lk(lock_);
    auto iter = sessions_.find(session_name);
    if(iter != sessions_.end())
    {
        return iter->second;
    }

    auto list = StringUtils::SplitString(session_name, "/");
    if(list.size() != 3)
    {
        LIVE_ERROR << "create session failed. Invalid session name: " << session_name;
        return session_null;
    }

    ConfigPtr config = sConfigMgr->GetConfig();
}
