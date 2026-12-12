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

using namespace wyan::log;
using namespace wyan::timer;
using namespace wyan::task;

std::thread t;

void TestLog()
{
    t = std::thread([]()
                    {
        while (true)
        {
            LOG_INFO << "test info !!! now: " << TTime::NowMs();
            LOG_DEBUG << " test deubg!!! now: " << TTime::NowMs();
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        } });
}

int main()
{
    FileLogPtr log = sFileMgr->GetFileLog("../local_log/test.log");
    log->SetRotate(kRotateMinute);
    g_logger = new Logger(log);
    g_logger->SetLogLevel(kTrace);

    TaskPtr task4 = std::make_shared<Task>([](const TaskPtr &task)
                                           {
                                                sFileMgr->OnCheck();
                                                task->Restart(); }, 1000);

    sTaskMgr->Add(task4);
    TestLog();
    while (1)
    {
        sTaskMgr->OnWork();
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }

    return EXIT_SUCCESS;
}