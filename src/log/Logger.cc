#include "log/Logger.h"
#include <iostream>

using namespace wyan::log;

Logger::Logger(const FileLogPtr &log): log_(log) {

}


void Logger::SetLogLevel(const LogLevel &level)
{
    level_ = level;
}

LogLevel Logger::GetLogLevel() const
{
    return level_;
}

 void Logger::SetFileLog(const FileLogPtr &log) {
    log_ = log;
 }

void Logger::Write(const std::string &msg)
{
    if(log_) {
        log_->WriteLog(msg);
    }
    std::cout << msg;
}
