#pragma once
#include "singleton/NonCopyable.h"
#include <thread>
#include <assert.h>

namespace wyan
{
    namespace base
    {
        template <typename T>
        class Singleton : public NonCopyable
        {
        public:
            Singleton() = delete;
            ~Singleton() = delete;

            static T *&Instance()
            {
                pthread_once(&ponce_, &Singleton::init);
                assert(value_ != nullptr);
                return value_;
            }

        private:
            static void init()
            {
                value_ = new T();
            }

        private:
            static pthread_once_t ponce_;
            static T *value_;
        };

        template<typename T> pthread_once_t Singleton<T>::ponce_ = PTHREAD_ONCE_INIT;
        template<typename T> T* Singleton<T>::value_ = nullptr;
    }
}