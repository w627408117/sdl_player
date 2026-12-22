#pragma once
#include "singleton/NonCopyable.h"
#include "log/FileLog.h"
#include <string>

namespace wyan
{
    namespace log
    {
        enum LogLevel
        {
            kTrace,
            kDebug,
            kInfo,
            kWarn,
            kError,
            kMaxNumOfLogLevel,
        };

        class Logger : public wyan::base::NonCopyable
        {
        public:
            Logger(const FileLogPtr &log);
            ~Logger() = default;

            void SetLogLevel(const LogLevel &level);
            LogLevel GetLogLevel() const;
            void Write(const std::string &msg);
            void SetFileLog(const FileLogPtr &log);

        private:
            LogLevel level_{kDebug};
            FileLogPtr log_;
        };
    }
}