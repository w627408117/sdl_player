#include "Event.h"
#include "EventLoop.h"
#include <unistd.h>

using namespace wyan::event;

Event::Event(EventLoop *loop): loop_(loop)
{

}
Event::Event(EventLoop *loop, int fd): loop_(loop), fd_(fd)
{

}
Event::~Event()
{
    if(fd_ > 0) {
        ::close(fd_);
        fd_ = -1;
    }
}

bool Event::EnableWriting(bool enable)
{
    
}
bool Event::EnableReading(bool enable)
{
}
int Event::Fd() const {

}