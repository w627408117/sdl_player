#include "log/LogStream.h"
#include "timer/TTime.h"
#include <string>
#include <cstring>
#include <unistd.h>
#include <sys/syscall.h>

using namespace wyan::log;
Logger *wyan::log::g_logger = nullptr;

static thread_local pid_t thread_id = 0;

const char *log_string[] = {
    " TRACE ",
    " DEBUG ",
    " INFO ",
    " WARN ",
    " ERROR "};

LogStream::LogStream(Logger *logger, const char *file, int line, LogLevel l, const char *func) : logger_(logger)
{
    const char *file_name = strrchr(file, '/');
    if (file_name)
    {
        file_name = file_name + 1;
    }
    else
    {
        file_name = file;
    }

    stream_ << thread_id;
    stream_ << log_string[l];
    stream_ << "[" << file_name << ":" << line << "]";
    if(func) {
        stream_ << "[" << func << "]";
    }
}

LogStream::~LogStream() {
    stream_ << "\n";
    logger_->Write(stream_.str());
}
