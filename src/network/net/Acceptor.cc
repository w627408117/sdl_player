#include "network/net/Acceptor.h"
#include "network/base/NetWork.h"
#include <iostream>

using namespace wyan::net;

Acceptor::Acceptor(EventLoop *loop, const InetAddress &addr) : Event(loop), addr_(addr)
{
}

Acceptor::~Acceptor()
{
    Stop();
    if (socket_opt_)
    {
        delete socket_opt_;
        socket_opt_ = nullptr;
    }
}

void Acceptor::SetAccpetCallback(const AcceptCallback &cb)
{
    accept_cb_ = cb;
}
void Acceptor::SetAccpetCallback(AcceptCallback &&cb)
{
    accept_cb_ = std::move(cb);
}
void Acceptor::Start()
{
    std::cout << "Acceptor::Start" << std::endl;
    loop_->RunInLoop([this]()
                     { Open(); });
}
void Acceptor::Stop()
{
    loop_->DelEvent(std::dynamic_pointer_cast<Acceptor>(shared_from_this()));
}
void Acceptor::OnRead()
{

    std::cout << "Accpetor.OnRead()" << std::endl;

    if (!socket_opt_)
    {
        return;
    }

    while (true)
    {
        InetAddress addr;
        auto sock = socket_opt_->Accept(&addr);
        if (sock >= 0)
        {
            if (accept_cb_)
            {
                accept_cb_(sock, addr);
            }
        }
        else
        {
            if (errno != EINTR && errno != EAGAIN)
            {
                NETWORK_ERROR << "acceptor error.errno: " << errno;
                OnClose();
            }
            break;
        }
    }
}
void Acceptor::OnError(const std::string &msg)
{
    NETWORK_ERROR << "acceptor error: " << msg;
    OnClose();
}
void Acceptor::OnClose()
{
    Stop();
    Open();
}

void Acceptor::Open()
{
    std::cout << "Acceptor Open" << std::endl;
    if (fd_ > 0)
    {
        ::close(fd_);
        fd_ = -1;
    }

    if (addr_.IsIpV6())
    {
        fd_ = SocketOpt::CreateNonblockingTcpSocket(AF_INET6);
    }
    else
    {
        fd_ = SocketOpt::CreateNonblockingTcpSocket(AF_INET);
    }

    if (fd_ < 0)
    {
        NETWORK_ERROR << "socket failed.errno: " << errno;
        exit(-1);
    }

    if (socket_opt_)
    {
        delete socket_opt_;
        socket_opt_ = nullptr;
    }

    loop_->AddEvent(std::dynamic_pointer_cast<Acceptor>(shared_from_this()));
    socket_opt_ = new SocketOpt(fd_);
    socket_opt_->SetReuseAddr(true);
    socket_opt_->SetReusePort(true);
    int ret = socket_opt_->BindAddress(addr_);
    if (ret < 0)
    {
        NETWORK_ERROR << "bind failed, errno: "
                      << errno << ", error: " << strerror(errno);
        return;
    }
    ret = socket_opt_->Listen();
    if (ret < 0)
    {
        NETWORK_ERROR << "listen failed, errno: "
                      << errno << ", error: " << strerror(errno);
        return;
    }
}