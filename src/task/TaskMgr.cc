#include "task/TaskMgr.h"
#include "timer/TTime.h"

using namespace wyan::base;

void TaskMgr::OnWork()
{
    std::lock_guard<std::mutex> lk(lock_);
    int64_t now = wyan::timer::TTime::NowMs();
    for (auto iter = tasks_.begin(); iter != tasks_.end();)
    {
        if (iter->get()->When() < now)
        {
            iter->get()->Run();
            if (iter->get()->When() < now)
            {
                iter = tasks_.erase(iter);
                continue;
            }
        }
        iter++;
    }
}
bool TaskMgr::Add(wyan::task::TaskPtr &task)
{
    std::lock_guard<std::mutex> lk(lock_);
    auto iter = tasks_.find(task);
    if(iter != tasks_.end()) {
        return false;
    }

    tasks_.emplace(task);
    return true;
}

bool TaskMgr::Del(wyan::task::TaskPtr &task)
{
    std::lock_guard<std::mutex> lk(lock_);
    tasks_.erase(task);
    return true;
}