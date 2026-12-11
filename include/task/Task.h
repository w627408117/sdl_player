#pragma once
#include <memory>
#include <functional>
#include <cstdint>

namespace wyan
{
    namespace task
    {
        class Task;
        using TaskPtr = std::shared_ptr<Task>;
        using TaskCallback = std::function<void(const TaskPtr &)>;

        /**
         * 这个后续再了解下
         */
        class Task : public std::enable_shared_from_this<Task>
        {
        public:
            Task(const TaskCallback &cb, int64_t interval);
            Task(const TaskCallback &&cb, int64_t interval);

            void Run();
            void Restart();

            int64_t When() const
            {
                return when_;
            }

        protected:
            int64_t interval_{0};
            int64_t when_{0};
            TaskCallback cb_;
        };
    }
}