#pragma once

#include "network/base/InetAddress.h"
#include "network/base/SocketOpt.h"
#include "network/net/Event.h"
#include "network/net/EventLoop.h"
#include <cstring>
#include <functional>

namespace wyan
{
    namespace net
    {

        using namespace wyan::event;

        using AcceptCallback = std::function<void(int sock, const InetAddress &addr)>;

        class Acceptor : public Event
        {
        public:
            Acceptor(EventLoop *loop, const InetAddress &addr);
            ~Acceptor();

            void SetAccpetCallback(const AcceptCallback &cb);
            void SetAccpetCallback(AcceptCallback &&cb);
            void Start();
            void Stop();
            void OnRead() override;
            void OnError(const std::string &msg) override;
            void OnClose() override;

        private:
            void Open();
            InetAddress addr_;
            AcceptCallback accept_cb_;
            SocketOpt *socket_opt_{nullptr};
        };
    }
}