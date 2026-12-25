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
        std::vector<TcpConnectionPtr> list;
        InetAddress server("127.0.0.1:34444");
        std::shared_ptr<Acceptor> acceptor = std::make_shared<Acceptor>(loop, server);
        acceptor->SetAccpetCallback([&loop, &server, &list](int fd, const InetAddress &addr)
                                    {
            std::cout << "host: " << addr.ToIpPort() << std::endl;
            TcpConnectionPtr connection = std::make_shared<TcpConnection>(loop, fd, server, addr);
            connection->SetReceMsgCallback([](const TcpConnectionPtr &con, MsgBuffer &buf){
                std::cout << "recv msg: " << buf.Peek() << std::endl;
                buf.RetrieveAll();
                con->Send(http_response, strlen(http_response));
            });

            connection->SetWriteCompleteCallback([&loop](const TcpConnectionPtr &con){
                std::cout << "write complete host: " << con->PeerAddr().ToIpPort() << std::endl;
                loop->DelEvent(con);
                con->ForceClose();
            });

            list.push_back(connection);
            loop->AddEvent(connection); });

        acceptor->Start();
        while (1)
        {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
    }
    return EXIT_SUCCESS;
}