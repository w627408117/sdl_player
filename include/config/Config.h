#pragma once

#include "json/json.h"
#include "singleton/NonCopyable.h"
#include "singleton/Singleton.h"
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

        class Config
        {
        public:
            Config() = default;
            ~Config() = default;

            bool LoadConfig(const std::string &file);
            LogInfoPtr &GetLogInfo();

            std::string name_;
            int32_t cpu_start_{0};
            int32_t thread_nums_{1};

        private:
            bool ParseLogInfo(const Json::Value &root);
            LogInfoPtr log_info_;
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

        #define sConfigMgr wyan::base::Singleton<wyan::config::ConfigMgr>::Instance();
    }
}