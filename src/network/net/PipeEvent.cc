#include "network/net/PipEvent.h"
#include "network/base/NetWork.h"
#include <unistd.h>
#include <fcntl.h>
#include <iostream>
#include <errno.h>

using namespace wyan::event;

PipeEvent::PipeEvent(EventLoop *loop) : Event(loop)
{
    int fd[2] = {
        0,
    };
    auto ret = ::pipe2(fd, O_NONBLOCK);
    if (ret < 0)
    {
        NETWORK_ERROR << "pipe one failed.";
        exit(-1);
    }

    fd_ = fd[0];
    write_fd_ = fd[1];
}
PipeEvent::~PipeEvent()
{
    if (write_fd_ > 0)
    {
        ::close(write_fd_);
        write_fd_ = -1;
    }
}

void PipeEvent::OnRead()
{
    std::cout << "PipeEvent.OnRead" << std::endl;
    int64_t tmp = 0;
    auto ret = ::read(fd_, &tmp, sizeof(tmp));
    if (ret < 0)
    {
        NETWORK_ERROR << "pipe read error.error: " << errno;
        return;
    }

    std::cout << " pipe read tmp: " << tmp << std::endl;
}

void PipeEvent::OnClose()
{
    if (write_fd_ > 0)
    {
        ::close(write_fd_);
        write_fd_ = -1;
    }
}
void PipeEvent::OnError(const std::string &msg)
{
    std::cout << "error: " << msg << std::endl;
}
void PipeEvent::Write(const char *data, size_t len)
{
    std::cout << "pipevent write" << std::endl;
    ::write(write_fd_, data, len);
}