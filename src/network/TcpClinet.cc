#include "network/TcpClient.h"
#include "network/base/NetWork.h"
#include "network/base/SocketOpt.h"
#include <iostream>

using namespace wyan::net;

TcpClient::TcpClient(EventLoop *loop, const InetAddress &server) : TcpConnection(loop, -1, InetAddress(), server), server_addr_(server)
{
}
TcpClient::~TcpClient()
{
    OnClose();
}

void TcpClient::SetConnectedCallback(const ConnectionCallback &cb)
{
    connected_cb_ = cb;
}
void TcpClient::SetCinnectedCallback(ConnectionCallback &&cb)
{
    connected_cb_ = std::move(cb);
}
void TcpClient::Connect()
{
    loop_->RunInLoop([this]()
                     { ConnectInLoop(); });
}

void TcpClient::OnRead()
{
    if (status_ == kTcpConStatusConnecting)
    {
        if (CheckError())
        {
            NETWORK_ERROR << "connect to server: " << server_addr_.ToIpPort() << " error: " << errno;
            OnClose();
            return;
        }
        UpdateConnectionStatus();
        return;
    }
    else if (status_ == kTcpConStatusConnected)
    {
        TcpConnection::OnRead();
    }
}
void TcpClient::OnWrite()
{
    if (status_ == kTcpConStatusConnecting)
    {
        if (CheckError())
        {
            NETWORK_ERROR << "connect to server: " << server_addr_.ToIpPort() << " error: " << errno;
            OnClose();
            return;
        }
        UpdateConnectionStatus();
        return;
    }
    else if (status_ == kTcpConStatusConnected)
    {
        TcpConnection::OnWrite();
    }
}
void TcpClient::OnClose()
{
    if (status_ == kTcpConStatusConnecting || status_ == kTcpConStatusConnected)
    {
        loop_->DelEvent(std::dynamic_pointer_cast<TcpClient>(shared_from_this()));
    }
    status_ = kTcpConStatusConnected;
    TcpConnection::OnClose();
}

void TcpClient::Send(std::list<BufferNodePtr> &list)
{
    if(status_ == kTcpConStatusConnected)
    {
        TcpConnection::Send(list);
    }
}
void TcpClient::Send(const char *buf, size_t size)
{
    if(status_ == kTcpConStatusConnected) 
    {
        TcpConnection::Send(buf, size);
    }
}

void TcpClient::ConnectInLoop()
{
    std::cout << " ConnectInLoop start " << std::endl;

    loop_->AssertInLoopThread();
    fd_ = SocketOpt::CreateNonblockingTcpSocket(AF_INET);
    if(fd_ < 0) 
    {
        std::cout << " fd_ < 0 " << std::endl;
        OnClose();
        return;
    }
    status_ = kTcpConStatusConnecting;
    loop_->AddEvent(std::dynamic_pointer_cast<TcpClient>(shared_from_this()));
    EnableWriting(true);
    EnableCheckIdleTimeout(3);
    SocketOpt opt(fd_);
    auto ret = opt.Connect(server_addr_);
    std::cout << "ret : " << ret << " : errno " << errno << " errno msg " << strerror(errno) << std::endl;
    if(ret == 0)
    {
        UpdateConnectionStatus();
        return;
    }
    else if(ret == -1)
    {
        if(errno != EINPROGRESS)
        {
            NETWORK_ERROR << "connect to server: " << server_addr_.ToIpPort() << " error: " << errno;
            OnClose();
            return;
        }
    }
}
void TcpClient::UpdateConnectionStatus()
{
    status_ = kTcpConStatusConnected;
    if(connected_cb_)
    {
        connected_cb_(std::dynamic_pointer_cast<TcpClient>(shared_from_this()), true);
    }
}
bool TcpClient::CheckError()
{
    int error = 0;
    socklen_t len = sizeof(error);
    ::getsockopt(fd_, SOL_SOCKET, SO_ERROR, &error, &len);
    return error != 0;
}