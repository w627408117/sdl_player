#pragma once

#include "singleton/NonCopyable.h"
#include "network/net/TcpConnection.h"
#include "Packet.h"
#include <memory>

namespace wyan
{
    namespace mmedia
    {
        using namespace wyan::net;
        using namespace wyan::base;
        using namespace wyan::packet;

        class MMediaHandler : public NonCopyable
        {
        public:
            virtual void OnNewConnection(const TcpConnectionPtr &conn) = 0;
            virtual void OnConnectionDestroy(const TcpConnectionPtr &conn) = 0;
            virtual void OnRecv(const TcpConnectionPtr &conn, const PacketPtr &data) = 0;
            virtual void OnRecv(const TcpConnectionPtr &conn, PacketPtr &&data) = 0;
            virtual void OnActive(const ConnectionPtr &conn) = 0;
        };
    }
}