#include "mmedia/rtmp/RtmpContext.h"
#include "mmedia/base/MMediaLog.h"
#include "mmedia/base/BytesReader.h"
#include "mmedia/base/BytesWriter.h"
#include "mmedia/rtmp/amf/AMFObject.h"


using namespace wyan::rtmp;

RtmpContext::RtmpContext(const TcpConnectionPtr &conn, RtmpHandler *handler, bool client) : handshake_(conn, client), connection_(conn), rtmp_handler_(handler)
{
}

int32_t RtmpContext::Parse(MsgBuffer &buf)
{
    int32_t ret = 0;
    if (state_ == kRtmpHandShake)
    {
        ret = handshake_.HandShake(buf);
        if (ret == 0)
        {
            state_ = kRtmpMessage;
            if (buf.ReadableBytes() > 0)
            {
                return Parse(buf);
            }
            else if (ret == -1)
            {
                RTMP_ERROR << "rtmp handshake error. ";
            }
            else if (ret == 2)
            {
                state_ = kRtmpWatingDone;
            }
        }
    }
    else if (state_ == kRtmpMessage)
    {
        return ParseMessage(buf);
    }
    return ret;
}
void RtmpContext::OnWriteComplete()
{
    if (state_ == kRtmpHandShake)
    {
        handshake_.WriteComplete();
    }
    else if (state_ == kRtmpWatingDone)
    {
        state_ = kRtmpMessage;
    }
    else if (state_ == kRtmpMessage)
    {
        CheckAndSend();
    }
}
void RtmpContext::StartHandShake()
{
    handshake_.Start();
}

int32_t RtmpContext::ParseMessage(MsgBuffer &buf)
{
    uint8_t fmt;
    uint32_t csid, msg_len = 0, msg_sid = 0, timestamp = 0;
    uint8_t msg_type = 0;
    uint32_t total_bytes = buf.ReadableBytes();
    int32_t parsed = 0;

    while (total_bytes > 1)
    {
        const char *pos = buf.Peek();
        parsed = 0;
        fmt = (*pos >> 6) & 0x3F;
        csid = *pos & 0x3F;
        parsed++;

        if (csid == 0)
        {
            if (total_bytes < 2)
            {
                return 1;
            }
            csid = 64;
            csid += *((uint8_t *)(pos + parsed));
            parsed++;
        }
        else if (csid == 1)
        {
            if (total_bytes < 3)
            {
                return 1;
            }

            csid = 64;
            csid += *((uint8_t *)(pos + parsed));
            parsed++;
            csid += *((uint8_t *)(pos + parsed));
            parsed++;
        }

        int size = total_bytes - parsed;
        if (size == 0 || (fmt == 0 && size < 11) || (fmt == 1 && size < 7) || (fmt == 2 && size < 3))
        {
            return 1;
        }

        msg_len = 0;
        msg_sid = 0;
        msg_type = 0;
        timestamp = 0;
        int32_t ts = 0;

        RtmpMsgHeaderPtr &prev = in_message_headers_[csid];
        if (!prev)
        {
            prev = std::make_shared<RtmpMsgHeader>();
        }

        if (fmt == kRtmpFmt0)
        {
            ts = ByteReader::ReadUint24T(pos + parsed);
            parsed += 3;
            in_deltas_[csid] = 0;
            timestamp = ts;
            msg_len = ByteReader::ReadUint24T(pos + parsed);
            parsed += 3;
            msg_type = ByteReader::ReadUint8T(pos + parsed);
            parsed += 1;
            memcpy(&msg_sid, pos + parsed, 4);
            parsed += 4;
        }
        else if (fmt == kRtmpFmt1)
        {
            ts = ByteReader::ReadUint24T(pos + parsed);
            parsed += 3;
            in_deltas_[csid] = ts;
            timestamp = ts + prev->timestamp;
            msg_len = ByteReader::ReadUint24T(pos + parsed);
            parsed += 3;
            msg_type = ByteReader::ReadUint8T(pos + parsed);
            parsed += 1;
            msg_sid = prev->msg_sid;
        }
        else if (fmt == kRtmpFmt2)
        {
            ts = ByteReader::ReadUint24T(pos + parsed);
            parsed += 3;
            in_deltas_[csid] = ts;
            timestamp = ts + prev->timestamp;
            msg_len = prev->msg_len;
            msg_type = prev->msg_type;
            msg_sid = prev->msg_sid;
        }
        else if (fmt == kRtmpFmt3)
        {
            timestamp = in_deltas_[csid] + prev->timestamp;
            msg_len = prev->msg_len;
            msg_type = prev->msg_type;
            msg_sid = prev->msg_sid;
        }

        bool ext = (ts == 0xFFFFFF);
        if (fmt == kRtmpFmt3)
        {
            ext = in_ext_[csid];
        }
        in_ext_[csid] = ext;
        if (ext)
        {
            if (total_bytes - parsed < 4)
            {
                return 1;
            }

            ts = ByteReader::ReadUint32T(pos + parsed);
            parsed += 4;
            if (fmt != kRtmpFmt0)
            {
                timestamp = ts + prev->timestamp;
                in_deltas_[csid] = ts;
            }
        }

        PacketPtr &packet = in_packets_[csid];
        if (!packet)
        {
            packet = Packet::NewPacket(msg_len);
        }

        RtmpMsgHeaderPtr header = packet->Ext<RtmpMsgHeader>();
        if (!header)
        {
            header = std::make_shared<RtmpMsgHeader>();
            packet->SetExt(header);
        }

        header->cs_id = csid;
        header->msg_len = msg_len;
        header->msg_sid = msg_sid;
        header->msg_type = msg_type;
        header->timestamp = timestamp;

        int bytes = std::min(packet->Space(), in_chunck_size_);
        if (total_bytes - parsed < bytes)
        {
            return 1;
        }

        const char *body = packet->Data() + packet->PacketSize();
        memcpy((void *)body, pos + parsed, bytes);
        packet->UpdatePacketSize(bytes);
        parsed += bytes;

        buf.Retrieve(parsed);
        total_bytes -= parsed;

        prev->cs_id = csid;
        prev->msg_len = msg_len;
        prev->msg_sid = msg_sid;
        prev->msg_type = msg_type;
        prev->timestamp = timestamp;

        if (packet->Space() == 0)
        {
            packet->SetPacketType(msg_type);
            packet->SetTimeStamp(timestamp);
            MessageComplete(std::move(packet));
            packet.reset();
        }
    }

    return 1;
}
void RtmpContext::MessageComplete(PacketPtr &&data)
{
    RTMP_TRACE << "recv message type: " << data->PacketType() << " len: " << data->PacketSize() << std::endl;
}
bool RtmpContext::BuildChunk(const PacketPtr &packet, uint32_t timestamp = 0, bool fmt0 = false)
{
    RtmpMsgHeaderPtr h = packet->Ext<RtmpMsgHeader>();
    if (h)
    {
        out_sending_packets_.emplace_back(packet);
        RtmpMsgHeaderPtr &prev = out_message_headers_[h->cs_id];
        bool use_delta = !fmt0 && !prev && timestamp >= prev->timestamp && h->msg_sid == prev->msg_sid;
        if (!prev)
        {
            prev = std::make_shared<RtmpMsgHeader>();
        }
        int fmt = kRtmpFmt0;

        if (use_delta)
        {
            fmt = kRtmpFmt1;
            timestamp -= prev->timestamp;
            if (h->msg_type == prev->msg_len)
            {
                fmt = kRtmpFmt2;
                if (timestamp == out_deltas_[h->cs_id])
                {
                    fmt = kRtmpFmt3;
                }
            }
        }

        char *p = out_current_;

        if (h->cs_id < 64)
        {
            *p++ = (char)((fmt << 6) | h->cs_id);
        }
        else if (h->cs_id < (64 + 256))
        {
            *p++ = (char)((fmt << 6) | 0);
            *p++ = (char)(h->cs_id - 64);
        }
        else
        {
            *p++ = (char)((fmt << 6) | 1);
            uint16_t cs = h->cs_id - 64;
            memcpy(p, &cs, sizeof(uint16_t));
            p += sizeof(uint16_t);
        }

        auto ts = timestamp;
        if (timestamp >= 0xFFFFFF)
        {
            ts = 0xFFFFFF;
        }

        if (fmt == kRtmpFmt0)
        {
            p += BytesWriter::WriteUint24T(p, ts);
            p += BytesWriter::WriteUint24T(p, h->msg_len);
            p += BytesWriter::WriteUint8T(p, h->msg_type);

            memcpy(p, &h->msg_sid, 4);
            p += 4;
            out_deltas_[h->cs_id] = 0;
        }
        else if (fmt == kRtmpFmt1)
        {
            p += BytesWriter::WriteUint24T(p, ts);
            p += BytesWriter::WriteUint24T(p, h->msg_len);
            p += BytesWriter::WriteUint8T(p, h->msg_type);
            out_deltas_[h->cs_id] = timestamp;
        }
        else if (fmt == kRtmpFmt2)
        {
            p += BytesWriter::WriteUint24T(p, ts);
            out_deltas_[h->cs_id] = timestamp;
        }

        if (ts == 0xFFFFFF)
        {
            memcpy(p, &timestamp, 4);
            p += 4;
        }

        // 这些是什么意思呢，后续可以看下
        BufferNodePtr nheader = std::make_shared<BufferNode>(out_current_, p - out_current_);
        sending_bufs_.emplace_back(std::move(nheader));
        out_current_ = p;

        prev->cs_id = h->cs_id;
        prev->msg_len = h->msg_len;
        prev->msg_sid = h->msg_sid;
        prev->msg_type = h->msg_type;

        if (fmt == kRtmpFmt0)
        {
            prev->timestamp = timestamp;
        }
        else
        {
            prev->timestamp += timestamp;
        }

        const char *body = packet->Data();
        int32_t bytes_parsed = 0;
        while (true)
        {
            const char *chunk = body + bytes_parsed;
            int32_t size = h->msg_len - bytes_parsed;
            size = std::min(size, out_chunk_size_);

            BufferNodePtr node = std::make_shared<BufferNode>((void *)chunk, size);
            sending_bufs_.emplace_back(std::move(node));
            bytes_parsed += size;

            if (bytes_parsed < h->msg_len)
            {
                if (out_current_ - out_buffer_ >= 4096)
                {
                    RTMP_ERROR << "rtmp had no enough out header buffer.";
                    break;
                }

                char *p = out_current_;

                if (h->cs_id < 64)
                {
                    *p++ = (char)(0xC0 | 0);
                }
                else if (h->cs_id < (64 + 256))
                {
                    *p++ = (char)(0xC0 | 0);
                    *p++ = (char)(h->cs_id - 64);
                }
                else
                {
                    *p++ = (char)(0xC0 | 1);
                    uint16_t cs = h->cs_id - 64;
                    memcpy(p, &cs, sizeof(uint16_t));
                    p += sizeof(uint16_t);
                }

                BufferNodePtr nheader = std::make_shared<BufferNode>(out_current_, p - out_current_);
                sending_bufs_.emplace_back(std::move(nheader));
                out_current_ = p;
            }
            else
            {
                break;
            }
        }
        return true;
    }
    return false;
}
void RtmpContext::Send()
{
    if (sending_)
    {
        return;
    }

    sending_ = true;
    for (int i = 0; i < 10; i++)
    {
        if (out_waiting_queue_.empty())
        {
            break;
        }

        PacketPtr packet = std::move(out_waiting_queue_.front());
        out_waiting_queue_.pop_front();
        BuildChunk(std::move(packet));
    }
    connection_->Send(sending_bufs_);
}
bool RtmpContext::Ready() const
{
    return !sending_;
}

bool RtmpContext::BuildChunk(PacketPtr &&packet, uint32_t timestamp = 0, bool fmt0 = false)
{
    RtmpMsgHeaderPtr h = packet->Ext<RtmpMsgHeader>();
    if (h)
    {
        out_sending_packets_.emplace_back(std::move(packet));
        RtmpMsgHeaderPtr &prev = out_message_headers_[h->cs_id];
        bool use_delta = !fmt0 && !prev && timestamp >= prev->timestamp && h->msg_sid == prev->msg_sid;
        if (!prev)
        {
            prev = std::make_shared<RtmpMsgHeader>();
        }
        int fmt = kRtmpFmt0;
        if (use_delta)
        {
            fmt = kRtmpFmt1;
            timestamp -= prev->timestamp;
            if (h->msg_type == prev->msg_type && h->msg_len == prev->msg_len)
            {
                fmt = kRtmpFmt2;
                if (timestamp == out_deltas_[h->cs_id])
                {
                    fmt = kRtmpFmt3;
                }
            }
        }

        char *p = out_current_;

        if (h->cs_id < 64)
        {
            *p++ = (char)((fmt << 6) | h->cs_id);
        }
        else if (h->cs_id < (64 + 256))
        {
            *p++ = (char)((fmt << 6) | 0);
            *p++ = (char)(h->cs_id - 64);
        }
        else
        {
            *p++ = (char)((fmt << 6) | 1);
            uint16_t cs = h->cs_id - 64;
            memcpy(p, &cs, sizeof(uint16_t));
            p += sizeof(uint16_t);
        }

        auto ts = timestamp;
        if (timestamp >= 0xFFFFFF)
        {
            ts = 0xFFFFFF;
        }

        if (fmt == kRtmpFmt0)
        {
            p += BytesWriter::WriteUint24T(p, ts);
            p += BytesWriter::WriteUint24T(p, h->msg_len);
            p += BytesWriter::WriteUint8T(p, h->msg_type);

            memcpy(p, &h->msg_sid, 4);
            p += 4;
            out_deltas_[h->cs_id] = 0;
        }
        else if (fmt == kRtmpFmt1)
        {
            p += BytesWriter::WriteUint24T(p, ts);
            p += BytesWriter::WriteUint24T(p, h->msg_len);
            p += BytesWriter::WriteUint8T(p, h->msg_type);
            out_deltas_[h->cs_id] = timestamp;
        }
        else if (fmt == kRtmpFmt2)
        {
            p += BytesWriter::WriteUint24T(p, ts);
            out_deltas_[h->cs_id] = timestamp;
        }

        if (ts == 0xFFFFFF)
        {
            memcpy(p, &timestamp, 4);
            p += 4;
        }

        BufferNodePtr nheader = std::make_shared<BufferNode>(out_current_, p - out_current_);
        sending_bufs_.emplace_back(std::move(nheader));
        out_current_ = p;

        prev->cs_id = h->cs_id;
        prev->msg_len = h->msg_len;
        prev->msg_sid = h->msg_sid;
        prev->msg_type = h->msg_type;
        if (fmt == kRtmpFmt0)
        {
            prev->timestamp = timestamp;
        }
        else
        {
            prev->timestamp += timestamp;
        }

        const char *body = packet->Data();
        int32_t bytes_parsed = 0;
        while (true)
        {
            const char *chunk = body + bytes_parsed;
            int32_t size = h->msg_len - bytes_parsed;
            size = std::min(size, out_chunk_size_);

            BufferNodePtr node = std::make_shared<BufferNode>((void *)chunk, size);
            sending_bufs_.emplace_back(std::move(node));
            bytes_parsed += size;

            if (bytes_parsed < h->msg_len)
            {
                if (out_current_ - out_buffer_ >= 4096)
                {
                    RTMP_ERROR << "rtmp had no enough out header buffer.";
                    break;
                }
                char *p = out_current_;

                if (h->cs_id < 64)
                {
                    *p++ = (char)(0xC0 | h->cs_id);
                }
                else if (h->cs_id < (64 + 256))
                {
                    *p++ = (char)(0xC0 | 0);
                    *p++ = (char)(h->cs_id - 64);
                }
                else
                {
                    *p++ = (char)(0xC0 | 1);
                    uint16_t cs = h->cs_id - 64;
                    memcpy(p, &cs, sizeof(uint16_t));
                    p += sizeof(uint16_t);
                }
                if (ts == 0xFFFFFF)
                {
                    memcpy(p, &timestamp, 4);
                    p += 4;
                }

                BufferNodePtr nheader = std::make_shared<BufferNode>(out_current_, p - out_current_);
                sending_bufs_.emplace_back(std::move(nheader));
                out_current_ = p;
            }
            else
            {
                break;
            }
        }
        return true;
    }
    return false;
}
void RtmpContext::CheckAndSend()
{
    sending_ = false;
    out_current_ = out_buffer_;
    sending_bufs_.clear();
    out_sending_packets_.clear();

    if (!out_waiting_queue_.empty())
    {
        Send();
    }
    else
    {
        if (rtmp_handler_)
        {
            rtmp_handler_->OnActive(connection_);
        }
    }
}
void RtmpContext::PushOutQueue(PacketPtr &&packet)
{
    out_waiting_queue_.emplace_back(std::move(packet));
    Send();
}

void RtmpContext::HandleChunkSize(PacketPtr &packet)
{
    if (packet->PacketSize() >= 4)
    {
        auto size = ByteReader::ReadUint32T(packet->Data());
        RTMP_DEBUG << " recv chunk size in_chunk_size: " << in_chunck_size_ << " change to " << size;
        in_chunck_size_ = size;
    }
    else
    {
        RTMP_ERROR << "invalid chunk size packet msg_len: " << packet->PacketSize() << " host: " << connection_->PeerAddr().ToIpPort();
    }
}
void RtmpContext::HandleAckWindowSize(PacketPtr &packet)
{
    if (packet->PacketSize() >= 4)
    {
        auto size = ByteReader::ReadUint32T(packet->Data());
        RTMP_DEBUG << "recv ack window size ack_size_: " << in_chunck_size_ << " change to " << size;
        ack_size_ = size;
    }
    else
    {
        RTMP_ERROR << "invalid ack window size packet msg_len:" << packet->PacketSize() << " host: " << connection_->PeerAddr().ToIpPort();
    }
}
void RtmpContext::HandleUserMessage(PacketPtr &packet)
{
    auto msg_len = packet->PacketSize();
    if (msg_len < 6)
    {
        RTMP_ERROR << "invalid user control packet msg_len:" << packet->PacketSize()
                   << " host:" << connection_->PeerAddr().ToIpPort();
        return;
    }
    char *body = packet->Data();
    auto type = ByteReader::ReadUint16T(body);
    auto value = ByteReader::ReadUint32T(body + 2);

    RTMP_TRACE << "recv user control type:" << type << " value" << value << " host:" << connection_->PeerAddr().ToIpPort();
    switch (type)
    {
    case kRtmpEventTypeStreamBegin:
    {
        RTMP_TRACE << "recv stream begin value" << value << " host:" << connection_->PeerAddr().ToIpPort();
        break;
    }
    case kRtmpEventTypeStreamEOF:
    {
        RTMP_TRACE << "recv stream eof value" << value << " host:" << connection_->PeerAddr().ToIpPort();
        break;
    }
    case kRtmpEventTypeStreamDry:
    {
        RTMP_TRACE << "recv stream dry value" << value << " host:" << connection_->PeerAddr().ToIpPort();
        break;
    }
    case kRtmpEventTypeSetBufferLength:
    {
        RTMP_TRACE << "recv set buffer length value" << value << " host:" << connection_->PeerAddr().ToIpPort();
        if (msg_len < 10)
        {
            RTMP_ERROR << "invalid user control packet msg_len:" << packet->PacketSize()
                       << " host:" << connection_->PeerAddr().ToIpPort();
            return;
        }
        break;
    }
    case kRtmpEventTypeStreamRecorded:
    {
        RTMP_TRACE << "recv stream recoded value" << value << " host:" << connection_->PeerAddr().ToIpPort();
        break;
    }
    case kRtmpEventTypePingRequest:
    {
        RTMP_TRACE << "recv ping request value" << value << " host:" << connection_->PeerAddr().ToIpPort();
        SendUserCtrlMessage(kRtmpEventTypePingResponse, value, 0);
        break;
    }
    case kRtmpEventTypePingResponse:
    {
        RTMP_TRACE << "recv ping response value" << value << " host:" << connection_->PeerAddr().ToIpPort();
        break;
    }
    default:
        break;
    }
}
void RtmpContext::HandleAmfConmmand(PacketPtr &data, bool amf3 = false)
{
    RTMP_TRACE << "amf message len:" << data->PacketSize() << " host:" << connection_->PeerAddr().ToIpPort();

    const char *body = data->Data();
    int32_t msg_len = data->PacketSize();

    if (amf3)
    {
        body += 1;
        msg_len -= 1;
    }

    AMFObject obj;
    if (obj.Decode(body, msg_len) < 0)
    {
        RTMP_ERROR << "amf decode failed. host:" << connection_->PeerAddr().ToIpPort();
        return;
    }
    obj.Dump();
}

void RtmpContext::SendSetChunkSize()
{
    PacketPtr packet = Packet::NewPacket(64);
    RtmpMsgHeaderPtr header = std::make_shared<RtmpMsgHeader>();
    if (header)
    {
        header->cs_id = kRtmpCSIDCommand;
        header->msg_len = 0;
        header->msg_type = kRtmpMsgTypeChunkSize;
        header->timestamp = 0;
        header->msg_sid = kRtmpMsID0;
        packet->SetExt(header);
    }

    char *body = packet->Data();
    header->msg_len = BytesWriter::WriteUint32T(body, out_chunk_size_);
    packet->SetPacketSize(header->msg_len);
    RTMP_DEBUG << "send chunk size: " << out_chunk_size_ << " to host: " << connection_->PeerAddr().ToIpPort();
    PushOutQueue(std::move(packet));
}
void RtmpContext::SendAckWindowSize()
{
    PacketPtr packet = Packet::NewPacket(64);
    RtmpMsgHeaderPtr header = std::make_shared<RtmpMsgHeader>();
    if (header)
    {
        header->cs_id = kRtmpCSIDCommand;
        header->msg_len = 0;
        header->msg_type = kRtmpMsgTypeWindowACKSize;
        header->timestamp = 0;
        header->msg_sid = kRtmpMsID0;
        packet->SetExt(header);
    }

    char *body = packet->Data();
    header->msg_len = BytesWriter::WriteUint32T(body, ack_size_);
    packet->SetPacketSize(header->msg_len);
    RTMP_DEBUG << "send act size : " << ack_size_ << " to host: " << connection_->PeerAddr().ToIpPort();
    PushOutQueue(std::move(packet));
}
void RtmpContext::SendSetPeerBandwidth()
{
    PacketPtr packet = Packet::NewPacket(64);
    RtmpMsgHeaderPtr header = std::make_shared<RtmpMsgHeader>();
    if (header)
    {
        header->cs_id = kRtmpCSIDCommand;
        header->msg_len = 0;
        header->msg_type = kRtmpMsgTypeSetPeerBW;
        header->timestamp = 0;
        header->msg_sid = kRtmpMsID0;
        packet->SetExt(header);
    }

    char *body = packet->Data();
    body += BytesWriter::WriteUint32T(body, ack_size_);
    *body++ = 0x02;
    packet->SetPacketSize(5);
    RTMP_DEBUG << "send band width: " << ack_size_ << " to host: " << connection_->PeerAddr().ToIpPort();
    PushOutQueue(std::move(packet));
}
void RtmpContext::SendBytesRecv()
{
    if (in_bytes_ >= ack_size_)
    {
        PacketPtr packet = Packet::NewPacket(64);
        RtmpMsgHeaderPtr header = std::make_shared<RtmpMsgHeader>();
        if (header)
        {
            header->cs_id = kRtmpCSIDCommand;
            header->msg_len = 0;
            header->msg_type = kRtmpMsgTypeBytesRead;
            header->timestamp = 0;
            header->msg_sid = kRtmpMsID0;
            packet->SetExt(header);
        }

        char *body = packet->Data();
        header->msg_len = BytesWriter::WriteUint32T(body, in_bytes_);
        packet->SetPacketSize(header->msg_len);
        PushOutQueue(std::move(packet));
        in_bytes_ = 0;
    }
}
void RtmpContext::SendUserCtrlMessage(short nType, uint32_t value1, uint32_t value2)
{
    PacketPtr packet = Packet::NewPacket(64);
    RtmpMsgHeaderPtr header = std::make_shared<RtmpMsgHeader>();
    if (header)
    {
        header->cs_id = kRtmpCSIDCommand;
        header->msg_len = 0;
        header->msg_type = kRtmpMsgTypeuserControl;
        header->timestamp = 0;
        header->msg_sid = kRtmpMsID0;
        packet->SetExt(header);
    }

    char *body = packet->Data();
    char *p = body;

    p += BytesWriter::WriteUint16T(body, nType);
    p += BytesWriter::WriteUint32T(body, value1);
    if (nType == kRtmpEventTypeSetBufferLength)
    {
        p += BytesWriter::WriteUint32T(body, value2);
    }
    packet->SetPacketSize(header->msg_len);
    RTMP_DEBUG << "send user control type: " << nType << " value: " << value1 << " value2: " << value2 << " to host: " << connection_->PeerAddr().ToIpPort();
    PushOutQueue(std::move(packet));
}