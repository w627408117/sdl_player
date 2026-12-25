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
#include "network/net/TcpConnection.h"
#include "network/TcpServer.h"
#include "network/DnsService.h"

using namespace wyan::log;
using namespace wyan::timer;
using namespace wyan::task;
using namespace wyan::config;
using namespace wyan::event;
using namespace wyan::net;


int main()
{
    std::vector<InetAddressPtr> list;
    sDnsService->AddHost("www.baidu.com");
    sDnsService->Start();
    std::this_thread::sleep_for(std::chrono::seconds(2));
    list = sDnsService->GetHostAddress("www.baidu.com");
    for(auto &i : list) {
        std::cout << "ip: " << i->IP() << std::endl;
    }
    return EXIT_SUCCESS;
}