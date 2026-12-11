#include "task/Task.h"
#include "timer/TTime.h"

using namespace wyan::task;
using namespace wyan::timer;

Task::Task(const TaskCallback &cb, int64_t interval) : interval_(interval), when_(TTime::NowMs() + interval), cb_(cb)
{
}

Task::Task(const TaskCallback &&cb, int64_t interval) : interval_(interval), when_(TTime::NowMs() + interval), cb_(std::move(cb))
{
}

void Task::Run()
{
    if (cb_)
    {
        cb_(shared_from_this());
    }
}

void Task::Restart()
{
    when_ = interval_ + TTime::NowMs();
}