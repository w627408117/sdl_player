#pragma once

#include <json/json.h>
#include "singleton/NonCopyable.h"
#include "singleton/Singleton.h"
#include "config/DomainInfo.h"
#include "config/AppInfo.h"
#include "log/Logger.h"
#include "log/FileLog.h"
#include <string>
#include <cstdint>
#include <memory>
#include <mutex>

using namespace wyan::log;
using namespace wyan::base;

namespace wyan
{
    namespace config
    {
        struct LogInfo
        {
            wyan::log::LogLevel level;
            std::string path;
            std::string name;
            RotatType rotate_type{kRotateNone};
        };

        using LogInfoPtr = std::shared_ptr<LogInfo>;

        struct ServiceInfo
        {
            std::string addr;
            uint16_t port;
            std::string protocol;
            std::string transport;
        };

        using ServiceInfoPtr = std::shared_ptr<ServiceInfo>;

        using DomianInfoPtr = std::shared_ptr<DomainInfo>;
        using AppInfoPtr = std::shared_ptr<AppInfo>;

        class Config
        {
        public:
            Config() = default;
            ~Config() = default;

            bool LoadConfig(const std::string &file);
            LogInfoPtr &GetLogInfo();

            const std::vector<ServiceInfoPtr> &GetServiceInfos();
            const ServiceInfoPtr &GetServiceInfo(const std::string &protocol, const std::string &transport);
            bool ParseServiceInfo(const Json::Value &serviceObj);

            AppInfoPtr GetAppInfo(const std::string &domain, const std::string &app);
            DomianInfoPtr GetDomainInfo(const std::string &domain);

            std::string name_;
            int32_t cpu_start_{0};
            int32_t thread_nums_{1};
            int32_t cpus_{1};

        private:
            bool ParseDirectory(const Json::Value &root);
            bool ParseDomainPath(const std::string &path);
            bool ParseDomainFile(const std::string &file);
            bool ParseLogInfo(const Json::Value &root);

            LogInfoPtr log_info_;
            std::vector<ServiceInfoPtr> services_;
            std::unordered_map<std::string, DomianInfoPtr> domaininfos_;
            std::mutex lock_;
        };

        using ConfigPtr = std::shared_ptr<Config>;

        class ConfigMgr : public NonCopyable
        {
        public:
            ConfigMgr() = default;
            ~ConfigMgr() = default;

            bool LoadConfig(const std::string &file);
            ConfigPtr GetConfig();

        private:
            ConfigPtr config_;
            std::mutex lock_;
        };

        #define sConfigMgr wyan::base::Singleton<wyan::config::ConfigMgr>::Instance()
    }
}