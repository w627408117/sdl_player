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
#include "network/net/EventLoop.h"
#include "network/net/EventLoop.h"
#include "network/net/EventLoopThreadPool.h"
#include "network/net/EeventLoopThread.h"
#include "network/net/PipEvent.h"

using namespace wyan::log;
using namespace wyan::timer;
using namespace wyan::task;
using namespace wyan::config;
using namespace wyan::event;

std::thread th;
EventLoopThread eventloop_thread;

void TestEventLoopThread()
{
    eventloop_thread.Run();
    EventLoop *loop = eventloop_thread.Loop();

    if (loop)
    {
        std::cout << "loop: " << loop << std::endl;
        PipeEventPtr pipe = std::make_shared<PipeEvent>(loop);
        loop->AddEvent(pipe);
        int64_t test = 12345;
        pipe->Write((const char *)&test, sizeof(test));
        th = std::thread([&pipe]()
                         {
            while (1)
            {
                int64_t now = TTime::NowMs();
                pipe->Write((const char*)&now, sizeof(now));
                std::this_thread::sleep_for(std::chrono::seconds(1));
            } });

        while (1)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }
}

void TestEventLoopThreadPool()
{
    EventLoopThreadPool pool(2, 0, 2);
    pool.Start();

    EventLoop *loop = pool.GetNextLoop();
    std::cout << "loop: " << loop << std::endl;
    loop->RunAfter(1, [](){
        std::cout << "run after 1s now: " << TTime::Now() << std::endl;
    });
    loop->RunAfter(5, [](){
        std::cout << "run after 5s now: " << TTime::Now() << std::endl;
    });
    loop->RunEvery(1, [](){
        std::cout << "run every 1s now: " << TTime::Now() << std::endl;
    });
    loop->RunEvery(5, [](){
        std::cout << "run every 5s now: " << TTime::Now() << std::endl;
    });

    while (1)
    {
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }    
}

int main()
{
    TestEventLoopThread();
    TestEventLoopThreadPool();
    while (1)
    {
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
    return EXIT_SUCCESS;
}