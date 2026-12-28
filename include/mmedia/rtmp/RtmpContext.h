#pragma once

#include "network/net/TcpConnection.h"
#include "mmedia/rtmp/RtmpHandShake.h"
#include "mmedia/rtmp/RtmpHandler.h"
#include "mmedia/rtmp/RtmpHeader.h"
#include "mmedia/base/Packet.h"
#include <cstdint>
#include <unordered_map>

namespace wyan
{
    namespace rtmp
    {
        using namespace wyan::net;

        enum RtmpContextState 
        {
            kRtmpHandShake = 0,
            kRtmpWatingDone = 1,
            kRtmpMessage = 2,  
        };

        class RtmpContext
        {
            public:
                RtmpContext(const TcpConnectionPtr &conn, RtmpHandler *handler, bool client = false);
                ~RtmpContext() = default;

                int32_t Parse(MsgBuffer &buf);
                void OnWriteComplete();
                void StartHandShake();

                int32_t ParseMessage(MsgBuffer &buf);
                void MessageComplete(PacketPtr &&data);
                bool BuildChunk(const PacketPtr &packet, uint32_t timestamp = 0, bool fmt0 = false);
                void Send();
                bool Ready() const;
            private:
                bool BuildChunk(PacketPtr &&packet, uint32_t timestamp = 0, bool fmt0 = false);
                void CheckAndSend();
                void PushOutQueue(PacketPtr &&packet);
                RtmpHandShake handshake_;
                int32_t state_{kRtmpHandShake};
                TcpConnectionPtr connection_;
                RtmpHandler *rtmp_handler_{nullptr};
                std::unordered_map<uint32_t, RtmpMsgHeaderPtr> in_message_headers_;
                std::unordered_map<uint32_t, PacketPtr> in_packets_;
                std::unordered_map<uint32_t, uint32_t> in_deltas_;
                std::unordered_map<uint32_t, bool> in_ext_;
                int32_t in_chunck_size_{4096};
                char out_buffer_[4096];
                char *out_current_{nullptr};
                std::unordered_map<uint32_t, uint32_t> out_deltas_;
                std::unordered_map<uint32_t, RtmpMsgHeaderPtr> out_message_headers_;
                int32_t out_chunk_size_{4096};
                std::list<PacketPtr> out_waiting_queue_;
                std::list<BufferNodePtr> sending_bufs_;
                std::list<PacketPtr> out_sending_packtes_;
                bool sending_{false};
        };

        using RtmpContextPtr = std::shared_ptr<RtmpContext>;
    }
}