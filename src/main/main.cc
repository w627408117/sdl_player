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

using namespace wyan::log;
using namespace wyan::timer;
using namespace wyan::task;
using namespace wyan::config;
using namespace wyan::event;
using namespace wyan::net;

void TestClient()
{
    int sock = SocketOpt::CreateNonblockingTcpSocket(AF_INET);
    if (sock < 0)
    {
        std::cerr << "socket failed.sock: " << sock << " errno: " << errno << " errno msg : " << strerror(errno) << std::endl;
        return;
    }

    InetAddress client("127.0.0.1:34444");
    SocketOpt opt(sock);
    opt.SetNonBlocking(false);
    auto ret = opt.Connect(client);

    std::cout << "Connect ret:" << ret << " errno:" << errno << " errno msg: " << strerror(errno)
              << " local:" << opt.GetLocalAddr()->ToIpPort() << std::endl
              << " peer:" << opt.GetPeerAddr()->ToIpPort() << std::endl
              << std::endl;
}

void TestServer()
{
    int sock = SocketOpt::CreateNonblockingTcpSocket(AF_INET);
    if (sock < 0)
    {
        std::cerr << "socket failed.sock:" << sock << " errno:" << errno << " errno msg: " << strerror(errno) << std::endl;
        return;
    }
    InetAddress server("0.0.0.0:34444");
    SocketOpt opt(sock);
    opt.SetNonBlocking(false);
    opt.BindAddress(server);
    opt.Listen();
    InetAddress addr;
    auto ns = opt.Accept(&addr);

    std::cout << "Accept ret:" << ns << " errno:" << errno << " errno msg: " << strerror(errno) << std::endl
              << " addr:" << addr.ToIpPort() << std::endl
              << std::endl;
}

int main()
{
    TestClient();
    return EXIT_SUCCESS;
}