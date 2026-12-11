#pragma once

#include "task/Task.h"
#include "singleton/Singleton.h"
#include <unordered_set>
#include <mutex>

namespace wyan
{
    namespace base
    {
        class TaskMgr : public NonCopyable
        {
        public:
            TaskMgr() = default;
            ~TaskMgr() = default;

            void OnWork();
            bool Add(wyan::task::TaskPtr &task);
            bool Del(wyan::task::TaskPtr &task);

        private:
            std::unordered_set<wyan::task::TaskPtr> tasks_;
            std::mutex lock_;
        };
    }

    #define sTaskMgr wyan::base::Singleton<wyan::base::TaskMgr>::Instance()
}