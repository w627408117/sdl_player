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

using namespace wyan::log;
using namespace wyan::timer;
using namespace wyan::task;
using namespace wyan::config;
using namespace wyan::event;
using namespace wyan::net;

EventLoopThread eventloop_thread;
std::thread th;

const char *http_response = "HTTP/1.0 200 OK\r\nServer: tmms\r\nContent-Type: text/html\r\nContent-Length: 0\r\n\r\n";
int main()
{
    eventloop_thread.Run();
    EventLoop *loop = eventloop_thread.Loop();

    if (loop)
    {
        InetAddress listen("127.0.0.1:34444");
        TcpServer server(loop, listen);
        server.SetMessageCallback([](const TcpConnectionPtr &con, MsgBuffer &buf){
            std::cout << "host: " << con->PeerAddr().ToIpPort() << " msg: " << buf.Peek() << std::endl;
            buf.RetrieveAll();
            con->Send(http_response, strlen(http_response));
        });

        server.SetNewConnectionCallback([&loop](const TcpConnectionPtr &con) {
            con->SetWriteCompleteCallback([&loop](const TcpConnectionPtr &con) {
                std::cout << "write complete host: " << con->PeerAddr().ToIpPort() << std::endl;
                con->ForceClose();
            });
        });

        server.Start();
        while (1)
        {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
        
    }
    return EXIT_SUCCESS;
}