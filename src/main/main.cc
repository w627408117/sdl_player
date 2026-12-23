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

using namespace wyan::log;
using namespace wyan::timer;
using namespace wyan::task;
using namespace wyan::config;
using namespace wyan::event;
using namespace wyan::net;


std::thread th;
EventLoopThread eventloop_thread;

int main()
{
    std::string host;
    while (std::cin >> host)
    {
        InetAddress addr(host);
        std::cout << "host:" << host << std::endl
                  << " ip:" << addr.IP() << std::endl
                  << " port:" << addr.Port() << std::endl
                  << " lan:" << addr.IsLanIp() << std::endl
                  << " wan:" << addr.IsWanIp() << std::endl
                  << " loop:" << addr.IsLoopbackIp() << std::endl;
    }
    return EXIT_SUCCESS;
}