#pragma once
#include "log/Logger.h"
#include <sstream>

namespace wyan
{
    namespace log
    {
        extern Logger *g_logger;

        class LogStream
        {
        public:
            LogStream(Logger *logger, const char *file, int line, LogLevel l, const char *func = nullptr);
            ~LogStream();

            template <class T>
            LogStream &operator<<(const T &value)
            {
                stream_ << value;
                return *this;
            }

        private:
            std::ostringstream stream_;
            Logger *logger_{nullptr};
        };
    }
}

#define LOG_TRACE \
    if (wyan::log::g_logger->GetLogLevel() <= wyan::log::kTrace) \
        wyan::log::LogStream(wyan::log::g_logger, __FILE__, __LINE__, wyan::log::kTrace, __func__)

#define LOG_DEBUG                                                \
    if (wyan::log::g_logger->GetLogLevel() <= wyan::log::kDebug) \
        wyan::log::LogStream(wyan::log::g_logger, __FILE__, __LINE__, wyan::log::kDebug, __func__)

#define LOG_INFO \
    if (wyan::log::g_logger->GetLogLevel() <= wyan::log::kInfo) \
        wyan::log::LogStream(wyan::log::g_logger, __FILE__, __LINE__, wyan::log::kInfo, __func__)

#define LOG_WARN \
    wyan::log::LogStream(wyan::log::g_logger, __FILE__, __LINE__, wyan::log::kWarn, __func__)

#define LOG_ERROR \
    wyan::log::LogStream(wyan::log::g_logger, __FILE__, __LINE__, wyan::log::kError, __func__)