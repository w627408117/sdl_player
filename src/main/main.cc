#include <cstdlib>
#include "task/TaskMgr.h"
#include "timer/TTime.h"
#include <iostream>
#include <thread>
#include <chrono>
#include "log/FileLog.h"
#include "log/FileMgr.h"
#include "log/LogStream.h"
#include "log/Logger.h"
#include "task/Task.h"
#include "config/Config.h"

using namespace wyan::log;
using namespace wyan::timer;
using namespace wyan::task;
using namespace wyan::config;

std::thread t;

int main()
{

    g_logger = new Logger(nullptr);
    if (!sConfigMgr->LoadConfig("../config/config.json"))
    {
        std::cerr << "load config file failed." << std::endl;
        return -1;
    }

    ConfigPtr config = sConfigMgr->GetConfig();
    LogInfoPtr log_info = config->GetLogInfo();
    std::cout << "log level: " << log_info->level << " path: " << log_info->path << " name: " << log_info->name << std::endl;

    FileLogPtr log = sFileMgr->GetFileLog(log_info->path + log_info->name);
    if (!log)
    {
        std::cerr << "log can't open.exit." << std::endl;
        return -1;
    }
    log->SetRotate(log_info->rotate_type);
    g_logger->SetFileLog(log);
    g_logger->SetLogLevel(log_info->level);

    TaskPtr task4 = std::make_shared<Task>([](const TaskPtr &task)
                                           {
        sFileMgr->OnCheck();
        task->Restart(); }, 1000);
    
    sTaskMgr->Add(task4);
    while (1)
    {
        sTaskMgr->OnWork();
        std::this_thread::sleep_for(std::chrono::microseconds(50));
    }
    return EXIT_SUCCESS;
}