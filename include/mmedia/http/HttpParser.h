#pragma once

#include "mmedia/http/HttpTypes.h"
#include "mmedia/base/Packet.h"
#include "network/base/MsgBuffer.h"
#include "mmedia/http/HttpRequest.h"
#include <unordered_map>
#include <string>
#include <memory>
#include <cstdint>

namespace wyan
{
    namespace http
    {
        using namespace wyan::http;
        using namespace wyan::packet;
        using namespace wyan::net;

        enum HttpParserState
        {
            kExpectHeaders,
            kExpectNormalBody,
            kExpectStreamBody,
            kExpectHttpComplete,
            kExpectChunkLen,
            kExpectChunkBody,
            kExpectChunkComplete,
            kExpectLastEmptyChunk,

            kExpectContinue,
            kExpectError,
        };

        using HttpRequestPtr = std::shared_ptr<HttpReuqest>;

        class HttpParse
        {
            public:
                HttpParse() = default;
                ~HttpParse() = default;

                HttpParserState Parse(MsgBuffer &buf);
                const PacketPtr &Chunk() const;
                HttpStatusCode Reason() const;
                void ClearForNextHttp();
                void ClearForNextChunk();
                HttpRequestPtr GetHttpRequest() const 
                {
                    return req_;
                }
            private:
                void ParseStream(MsgBuffer &buf);
                void ParseNormalBody(MsgBuffer &buf);
                void ParseChunk(MsgBuffer &buf);
                void ParseHeaders();
                void ProcessMethodLine(const std::string &line);

                HttpParserState state_{kExpectHeaders};
                int32_t current_chunk_length_{0};
                int32_t current_content_length_{0};
                bool is_stream_{false};
                bool is_chunked_{false};
                bool is_request_{true};
                HttpStatusCode reason_{kUnknown};
                std::string header_;
                PacketPtr chunk_;
                HttpRequestPtr req_;
        };
    }
}