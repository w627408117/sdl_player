#pragma once

#include "singleton/NonCopyable.h"
#include "EventLoop.h"
#include "EeventLoopThread.h"
#include <vector>
#include <atomic>

using namespace wyan::base;

namespace wyan
{
    namespace event
    {
        using EventLoopThreadPtr = std::shared_ptr<EventLoopThread>;

        class EventLoopThreadPool : public NonCopyable
        {
        public:
            EventLoopThreadPool(int thread_num, int start = 0, int cpus = 4);
            ~EventLoopThreadPool();

            std::vector<EventLoop *> GetLoops() const;
            EventLoop *GetNextLoop();
            size_t Size();
            void Start();

        private:
            std::vector<EventLoopThreadPtr> threads_;
            std::atomic_int32_t loop_index_{0};
        };
    }
}