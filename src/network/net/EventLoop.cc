#include "network/net/EventLoop.h"
#include "network/base/NetWork.h"
#include <cstring>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>
#include <iostream>
#include "timer/TTime.h"

using namespace wyan::event;
using namespace wyan::timer;

static thread_local EventLoop *t_local_eventloop = nullptr;

EventLoop::EventLoop() : epoll_fd_(::epoll_create(1024)), epoll_events_(1024)
{
    if (t_local_eventloop)
    {
        NETWORK_ERROR << " there already had a eventloop!!!";
        exit(-1);
    }
    t_local_eventloop = this;
}

EventLoop::~EventLoop()
{
    Quit();
}

void EventLoop::Loop()
{
    looping_ = true;

    while (looping_)
    {
        std::cout << "EventLoop::Loop()" << std::endl;
        memset(&epoll_events_[0], 0x00, sizeof(struct epoll_event) * epoll_events_.size());
        std::cout << "epoll_wait" << std::endl;
        auto ret = ::epoll_wait(epoll_fd_, (struct epoll_event *)&epoll_events_[0], static_cast<int>(epoll_events_.size()), -1);
        std::cout << "epoll_wait ret" << ret << std::endl;
        if (ret >= 0)
        {
            for (int i = 0; i < ret; i++)
            {
                struct epoll_event &ev = epoll_events_[i];
                if (ev.data.fd <= 0)
                {
                    continue;
                }
                auto iter = events_.find(ev.data.fd);
                if (iter == events_.end())
                {
                    continue;
                }
                EventPtr &event = iter->second;

                if (ev.events & EPOLLERR)
                {
                    int error = 0;
                    socklen_t len = sizeof(error);
                    getsockopt(event->Fd(), SOL_SOCKET, SO_ERROR, &error, &len);
                    event->OnError(strerror(error));
                }
                else if ((ev.events & EPOLLHUP) && !(ev.events & EPOLLIN))
                {
                    std::cout << "event->OnClose()" << std::endl;
                    event->OnClose();
                }
                else if (ev.events & (EPOLLIN | EPOLLPRI))
                {
                    std::cout << "event->OnRead()" << std::endl;
                    event->OnRead();
                }
                else if (ev.events & EPOLLOUT)
                {
                    event->OnWrite();
                }
            }

            if (ret == epoll_events_.size())
            {
                epoll_events_.resize(epoll_events_.size() * 2);
            }
            RunFuctions();
            int64_t now = TTime::NowMs();
            wheel_.OnTimer(now);
        }
        else if (ret < 0)
        {
            NETWORK_ERROR << "epoll wait error.error: " << errno;
        }
    }
}
void EventLoop::Quit()
{
    looping_ = false;
}
void EventLoop::AddEvent(const EventPtr &event)
{
    auto iter = events_.find(event->Fd());
    if (iter != events_.end())
    {
        return;
    }
    event->event_ |= kEventRead;
    events_[event->Fd()] = event;

    struct epoll_event ev;
    memset(&ev, 0x00, sizeof(struct epoll_event));
    ev.events = event->event_;
    ev.data.fd = event->fd_;
    epoll_ctl(epoll_fd_, EPOLL_CTL_ADD, event->fd_, &ev);
}

void EventLoop::DelEvent(const EventPtr &event)
{
    auto iter = events_.find(event->Fd());
    if (iter != events_.end())
    {
        return;
    }

    events_.erase(iter);

    struct epoll_event ev;
    memset(&ev, 0x00, sizeof(struct epoll_event));
    ev.events = event->event_;
    ev.data.fd = event->fd_;
    epoll_ctl(epoll_fd_, EPOLL_CTL_DEL, event->fd_, &ev);
}

bool EventLoop::EnableEventWriting(const EventPtr &event, bool enable)
{
    std::cout << "EnableEventWriting" << std::endl;
    auto iter = events_.find(event->Fd());
    if (iter == events_.end())
    {
        std::cout << "cant find event fd: " << event->Fd() << std::endl;
        return false;
    }

    if (enable)
    {
        event->event_ |= kEventWrite;
    }
    else
    {
        event->event_ &= ~kEventWrite;
    }

    struct epoll_event ev;
    memset(&ev, 0x00, sizeof(struct epoll_event));
    ev.events = event->event_;
    ev.data.fd = event->fd_;
    epoll_ctl(epoll_fd_, EPOLL_CTL_MOD, event->fd_, &ev);
    return true;
}

bool EventLoop::EnableEventReading(const EventPtr &event, bool enable)
{
    auto iter = events_.find(event->Fd());
    if (iter == events_.end())
    {
        NETWORK_ERROR << "cant find event fd: " << event->Fd();
        return false;
    }

    if (enable)
    {
        event->event_ |= kEventRead;
    }
    else
    {
        event->event_ &= ~kEventRead;
    }

    struct epoll_event ev;
    memset(&ev, 0x00, sizeof(struct epoll_event));
    ev.events = event->event_;
    ev.data.fd = event->fd_;
    epoll_ctl(epoll_fd_, EPOLL_CTL_MOD, event->fd_, &ev);
    return true;
}

void EventLoop::AssertInLoopThread()
{
    if (!IsInLoopThread())
    {
        NETWORK_ERROR << "It is forbidden to run loop on other thread!!!";
        exit(-1);
    }
}
bool EventLoop::IsInLoopThread() const
{
    return this == t_local_eventloop;
}
void EventLoop::RunInLoop(const Func &f)
{
    if (IsInLoopThread())
    {
        f();
    }
    else
    {
        std::lock_guard<std::mutex> lk(lock_);
        functions_.push(f);
        WakeUp();
    }
}
void EventLoop::RunInLoop(Func &&f)
{
    std::cout << "RunInLoop" << std::endl;
    if (IsInLoopThread())
    {
        f();
    }
    else
    {
        std::lock_guard<std::mutex> lk(lock_);
        functions_.push(f);
        WakeUp();
    }
}

void EventLoop::InserEntry(uint32_t delay, EntryPtr entryPtr)
{
    if (IsInLoopThread())
    {
        wheel_.InsertEntry(delay, entryPtr);
    }
    else
    {
        RunInLoop([this, delay, entryPtr]()
                  { wheel_.InsertEntry(delay, entryPtr); });
    }
}
void EventLoop::RunAfter(double delay, const Func &cb)
{
    if (IsInLoopThread())
    {
        wheel_.RunAfter(delay, cb);
    }
    else
    {
        RunInLoop([this, delay, cb]()
                  { wheel_.RunAfter(delay, cb); });
    }
}
void EventLoop::RunAfter(double delay, Func &&cb)
{
    if (IsInLoopThread())
    {
        wheel_.RunAfter(delay, cb);
    }
    else
    {
        RunInLoop([this, delay, cb]()
                  { wheel_.RunAfter(delay, cb); });
    }
}

void EventLoop::RunEvery(double interval, const Func &cb)
{
    if (IsInLoopThread())
    {
        wheel_.RunEvery(interval, cb);
    }
    else
    {
        RunInLoop([this, interval, cb]()
                  { wheel_.RunEvery(interval, cb); });
    }
}

void EventLoop::RunEvery(double interval, Func &&cb)
{
    if (IsInLoopThread())
    {
        wheel_.RunEvery(interval, cb);
    }
    else
    {
        RunInLoop([this, interval, cb]()
                  { wheel_.RunEvery(interval, cb); });
    }
}

void EventLoop::RunFuctions()
{
    std::cout << "RunFunctions" << std::endl;
    std::lock_guard<std::mutex> lk(lock_);
    while (!functions_.empty())
    {
        const Func &f = functions_.front();
        f();
        functions_.pop();
    }
}
void EventLoop::WakeUp()
{
    std::cout << "EventLoop wakeup()" << std::endl;
    if (!pipe_event_)
    {
        pipe_event_ = std::make_shared<PipeEvent>(this);
        AddEvent(pipe_event_);
    }
    int64_t tmp = 1;
    pipe_event_->Write((const char *)&tmp, sizeof(tmp));
}