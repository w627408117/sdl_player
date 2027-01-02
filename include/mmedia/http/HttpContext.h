#pragma once

#include "mmedia/http/HttpParser.h"
#include "mmedia/http/HttpRequest.h"
#include "mmedia/base/Packet.h"
#include "mmedia/http/HttpHandler.h"
#include "network/net/TcpConnection.h"
#include <string>

namespace wyan
{
    namespace http
    {
        using namespace wyan::http;
        using namespace wyan::packet;
        using namespace wyan::net;

        enum HttpContextPostState
        {
            kHttpContextPostInit,
            kHttpContextPostHttp,
            kHttpContextPostHttpHeader,
            kHttpContextPostHttpBody,
            kHttpContextPostHttpStreamHeader,
            kHttpContextPostHttpStreamChunk,
            kHttpContextPostChunkHeader,
            kHttpContextPostChunkLen,
            kHttpContextPostChunkBody,
            kHttpContextPostChunkEOF
        };

        class HttpContext
        {
        public:
            HttpContext(const TcpConnectionPtr &conn, HttpHandler *handler);
            ~HttpContext() = default;

            int32_t Parse(MsgBuffer &buf);
            bool PostRequest(const std::string &header_and_body);
            bool PostRequest(const std::string &header, PacketPtr &packet);
            bool PostRequest(HttpRequestPtr &request);
            bool PostChunkHeader(const std::string &header);
            void PostChunk(PacketPtr &chunk);
            void PostEofChunk();
            bool PostStreamHeader(const std::string &header);
            bool PostStreamChunk(PacketPtr &packet);
            void WriteComplete(const TcpConnectionPtr &);

        private:
            TcpConnectionPtr connection_;
            HttpParse http_parser_;
            std::string header_;
            PacketPtr out_pakcet_;
            HttpContextPostState post_state_{kHttpContextPostInit};
            bool header_sent_;
            HttpHandler *handler_{nullptr};
        };
    }
}