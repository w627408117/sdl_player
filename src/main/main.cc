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
#include "network/TcpClient.h"
#include "network/UdpClient.h"
#include "network/UdpServer.h"
#include "mmedia/rtmp/RtmpHandShake.h"
#include "mmedia/rtmp/RtmpServer.h"
#include "mmedia/rtmp/RtmpHandler.h"
#include "mmedia/rtmp/RtmpClient.h"
#include "live/LiveService.h"

using namespace wyan::log;
using namespace wyan::timer;
using namespace wyan::task;
using namespace wyan::config;
using namespace wyan::event;
using namespace wyan::net;
using namespace wyan::rtmp;
using namespace wyan::live;

EventLoopThread eventloop_thread;
std::thread th;
using RtmpHandShakePtr = std::shared_ptr<RtmpHandShake>;
const char *http_request = "GET / HTTP/1.0\r\nHost: 192.168.1.200\r\nAccept: */*\r\nContent-Type: text/plain\r\nContent-Length: 0\r\n\r\n";
const char *http_response = "HTTP/1.0 200 OK\r\nServer: tmms\r\nContent-Type: text/html\r\nContent-Length: 0\r\n\r\n";

void TestTcpClient()
{
    std::cout << "TestTcpClient start" << std::endl;
    eventloop_thread.Run();
    EventLoop *loop = eventloop_thread.Loop();
    if (loop)
    {
        InetAddress server("127.0.0.1:34444");
        std::shared_ptr<TcpClient> client = std::make_shared<TcpClient>(loop, server);
        client->SetRecvMsgCallback([](const TcpConnectionPtr &con, MsgBuffer &buf)
                                   {
            std::cout << "host:" << con->PeerAddr().ToIpPort() << " msg:" << buf.Peek() << std::endl;
            buf.RetrieveAll(); });
        client->SetCloseCallback([](const TcpConnectionPtr &con)
                                 {
            if(con)
            {
                std::cout << "11111host:" << con->PeerAddr().ToIpPort() << " closed." << std::endl;
            } });
        client->SetWriteCompleteCallback([](const TcpConnectionPtr &con)
                                         {
            if(con)
            {
                std::cout << "host:" << con->PeerAddr().ToIpPort() << " write complete. " << std::endl;
            } });
        client->SetConnectedCallback([](const TcpConnectionPtr &con, bool connected)
                                     {
            if(connected)
            {
                con->Send(http_request,strlen(http_request));
            } });
        client->Connect();
        while (1)
        {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
    }
}

void TestTcpServer()
{
    std::cout << "TestTcpServer start" << std::endl;
    eventloop_thread.Run();
    EventLoop *loop = eventloop_thread.Loop();

    if (loop)
    {
        InetAddress listen("127.0.0.1:34444");
        TcpServer server(loop, listen);
        server.SetMessageCallback([](const TcpConnectionPtr &con, MsgBuffer &buf)
                                  {
            std::cout << "host: " << con->PeerAddr().ToIpPort() << " msg: " << buf.Peek() << std::endl;
            buf.RetrieveAll();
            con->Send(http_response, strlen(http_response)); });

        server.SetNewConnectionCallback([&loop](const TcpConnectionPtr &con)
                                        { con->SetWriteCompleteCallback([&loop](const TcpConnectionPtr &con)
                                                                        {
                std::cout << "write complete host: " << con->PeerAddr().ToIpPort() << std::endl;
                con->ForceClose(); }); });

        server.Start();
        while (1)
        {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
    }
}

void initLog()
{
    FileLogPtr log = sFileMgr->GetFileLog("../local_log/test.log");
    log->SetRotate(kRotateMinute);
    g_logger = new Logger(log);
    g_logger->SetLogLevel(kTrace);
}

void TestUdpClient()
{
    std::cout << "TestUdpClient start" << std::endl;
    eventloop_thread.Run();
    EventLoop *loop = eventloop_thread.Loop();

    if (loop)
    {
        InetAddress server("127.0.0.1:34444");
        std::shared_ptr<UdpClient> client = std::make_shared<UdpClient>(loop, server);
        client->SetRecvMsgCallback([](const InetAddress &addr, MsgBuffer &buf)
                                   {
            std::cout << "host: " << addr.ToIpPort() << " msg: " << buf.Peek() << std::endl;
            buf.RetrieveAll(); });

        client->SetCloseCallback([](const UdpSocketPtr &con)
                                 {
            if(con) {
                std::cout << "host: " << con->PeerAddr().ToIpPort() << " closed. " << std::endl;
            } });

        client->SetWriteCompleteCallback([](const UdpSocketPtr &con)
                                         {
            if(con) 
            {
                std::cout << "host: " << con->PeerAddr().ToIpPort() << " write complete. " << std::endl;
            } });

        client->SetConnectedCallback([&client](const UdpSocketPtr &con, bool connected)
                                     {
            if(connected)
            {
                client->Send("11111", strlen("11111"));
            } });
        client->Connect();
        while (1)
        {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
    }
}

void TestUdpServer()
{

    std::cout << "TestUdpServer start" << std::endl;

    eventloop_thread.Run();
    EventLoop *loop = eventloop_thread.Loop();

    if (loop)
    {
        InetAddress listen("127.0.0.1:34444");
        std::shared_ptr<UdpServer> server = std::make_shared<UdpServer>(loop, listen);
        server->SetRecvMsgCallback([&server](const InetAddress &addr, MsgBuffer &buf)
                                   {
            std::cout << "host: " << addr.ToIpPort() << " msg: " << buf.Peek() << std::endl;
            struct sockaddr_in6 sock_addr;
            addr.GetSockAddr((struct sockaddr*)&sock_addr);
            server->Send(buf.Peek(), buf.ReadableBytes(), (struct sockaddr *)&sock_addr, sizeof(sock_addr));
            buf.RetrieveAll(); });

        server->SetCloseCallback([](const UdpSocketPtr &con)
                                 {
            if(con)
            {
                std::cout << "host:" << con->PeerAddr().ToIpPort() << " closed." << std::endl;
            } });

        server->SetWriteCompleteCallback([](const UdpSocketPtr &con)
                                         {
            if(con)
            {
                std::cout << "host:" << con->PeerAddr().ToIpPort() << " write complete. " << std::endl;
            } });

        server->Start();
        while (1)
        {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
    }
}

void rtmpHandShakeClient()
{
    eventloop_thread.Run();
    EventLoop *loop = eventloop_thread.Loop();

    if (loop)
    {
        InetAddress server("127.0.0.1:34444");
        std::shared_ptr<TcpClient> client = std::make_shared<TcpClient>(loop, server);
        client->SetRecvMsgCallback([](const TcpConnectionPtr &con, MsgBuffer &buf)
                                   {
            RtmpHandShakePtr shake = con->GetContext<RtmpHandShake>(kNormalContext);
            shake->HandShake(buf); });

        client->SetCloseCallback([](const TcpConnectionPtr &con)
                                 {
            if(con)
            {
                std::cout << "host: " << con->PeerAddr().ToIpPort() << " closed." << std::endl;
            } });

        client->SetWriteCompleteCallback([](const TcpConnectionPtr &con)
                                         {
            if(con)
            {
                std::cout << "host: " << con->PeerAddr().ToIpPort() << " write complete " << std::endl;
                RtmpHandShakePtr shake = con->GetContext<RtmpHandShake>(kNormalContext);
                shake->WriteComplete();
            } });

        client->SetConnectedCallback([](const TcpConnectionPtr &con, bool connected)
                                     {
            if(connected)
            {
                RtmpHandShakePtr shake = std::make_shared<RtmpHandShake>(con, true);
                con->SetContext(kNormalContext, shake);
                shake->Start();
            } });

        client->Connect();

        while (1)
        {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
    }
}

void rtmpHandShakeServer()
{
    eventloop_thread.Run();
    EventLoop *loop = eventloop_thread.Loop();

    if (loop)
    {
        InetAddress listen("127.0.0.1:34444");
        TcpServer server(loop, listen);
        server.SetMessageCallback([](const TcpConnectionPtr &con, MsgBuffer &buf)
                                  {
            RtmpHandShakePtr shake = con->GetContext<RtmpHandShake>(kNormalContext);
            shake->HandShake(buf); });

        server.SetNewConnectionCallback([&loop](const TcpConnectionPtr &con)
                                        {
            RtmpHandShakePtr shake = std::make_shared<RtmpHandShake>(con, false);
            con->SetContext(kNormalContext, shake);
            shake->Start();
            con->SetWriteCompleteCallback([&loop](const TcpConnectionPtr &con){
                std::cout << "write complete host: " << con->PeerAddr().ToIpPort() << std::endl;
                RtmpHandShakePtr shake = con->GetContext<RtmpHandShake>(kNormalContext);
                shake->WriteComplete();
            }); });

        server.Start();

        while (1)
        {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
    }
}

void TestRtmpServer()
{
    eventloop_thread.Run();
    EventLoop *loop = eventloop_thread.Loop();

    if (loop)
    {
        InetAddress listen("127.0.0.1:34444");
        RtmpServer server(loop, listen);
        server.Start();

        while (1)
        {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
    }
}

class RtmpHandlerImpl : public RtmpHandler
{
public:
    void OnNewConnection(const TcpConnectionPtr &conn) override
    {
    }
    void OnConnectionDestroy(const TcpConnectionPtr &conn) override
    {
    }
    void OnRecv(const TcpConnectionPtr &conn, const PacketPtr &data) override
    {
        std::cout << "recv type:" << data->PacketType() << " size:" << data->PacketSize() << std::endl;
    }
    void OnRecv(const TcpConnectionPtr &conn, PacketPtr &&data) override
    {
        std::cout << "recv type:" << data->PacketType() << " size:" << data->PacketSize() << std::endl;
    }
    void OnActive(const ConnectionPtr &conn)
    {
    }
    bool OnPlay(const TcpConnectionPtr &conn, const std::string &session_name, const std::string &param) { return false; }
    virtual bool OnPublish(const TcpConnectionPtr &conn, const std::string &session_name, const std::string &param) { return false; }
    virtual void OnPause(const TcpConnectionPtr &conn, bool pause) {}
    virtual void OnSeek(const TcpConnectionPtr &conn, double time) {}
};

void TestRtmpClient()
{
    eventloop_thread.Run();
    EventLoop *loop = eventloop_thread.Loop();

    if (loop)
    {
        RtmpClient client(loop, new RtmpHandlerImpl());
        client.Play("rtmp://127.0.0.1:34444/live/test");
        while (1)
        {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
    }
}

void TestRtmpServer2()
{
    eventloop_thread.Run();
    EventLoop *loop = eventloop_thread.Loop();

    if (loop)
    {
        InetAddress listen("127.0.0.1:34444");
        RtmpServer server(loop, listen);

        server.Start();
        while (1)
        {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
    }
}

void TestLiveService()
{
    sLiveService->Start();
}

void initConfig()
{
    sConfigMgr->LoadConfig("../config/config.json");
}

int main()
{
    initLog();
    initConfig();
    TestLiveService();
    return EXIT_SUCCESS;
}