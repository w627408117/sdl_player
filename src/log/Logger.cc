#include "log/Logger.h"
#include <iostream>

using namespace wyan::log;

void Logger::SetLogLevel(const LogLevel &level)
{
    level_ = level;
}

LogLevel Logger::GetLogLevel() const
{
    return level_;
}

void Logger::Write(const std::string &msg)
{
    std::cout << msg;
}
