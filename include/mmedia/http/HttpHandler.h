#pragma once

#include "mmedia/base/MMediaHandler.h"
#include "network/net/TcpConnection.h"
#include "mmedia/http/HttpRequest.h"

namespace wyan
{
    namespace http
    {
        using namespace wyan::http;
        using namespace wyan::packet;
        using namespace wyan::net;
        using namespace wyan::mmedia;

        using HttpRequestPtr = std::shared_ptr<HttpReuqest>;

        class HttpHandler : public MMediaHandler
        {
        public:
            virtual void OnSent(const TcpConnectionPtr &conn) = 0;
            virtual bool OnSentNextChunk(const TcpConnectionPtr &conn) = 0;
            virtual void OnRequest(const TcpConnectionPtr &conn, const HttpRequestPtr &req, const PacketPtr &packet) = 0;
        };
    }
}