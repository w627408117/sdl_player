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
#include "network/base/InetAddress.h"
#include "network/base/SocketOpt.h"
#include "network/net/Acceptor.h"

using namespace wyan::log;
using namespace wyan::timer;
using namespace wyan::task;
using namespace wyan::config;
using namespace wyan::event;
using namespace wyan::net;

EventLoopThread eventloop_thread;
std::thread th;

int main()
{
    eventloop_thread.Run();
    EventLoop *loop = eventloop_thread.Loop();

    if (loop)
    {
        InetAddress server("127.0.0.1:34444");
        std::shared_ptr<Acceptor> acceptor = std::make_shared<Acceptor>(loop, server);
        acceptor->SetAccpetCallback([](int fd, const InetAddress &addr){
            std::cout << "host: " << addr.ToIpPort() << std::endl;
        });
        acceptor->Start();
        while (1)
        {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }       
    }
    return EXIT_SUCCESS;
}