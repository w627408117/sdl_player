#include "mmedia/rtmp/RtmpHandShake.h"

#include "mmedia/base/MMediaLog.h"
#include "timer/TTime.h"
#include <cstdint>
#include <random>

#if OPENSSL_VERSION_NUMBER > 0x10100000L
#define HMAC_setup(ctx, key, len) \
    ctx = HMAC_CTX_new();         \
    HMAC_Init_ex(ctx, key, len, EVP_sha256(), 0)
#define HMAC_crunch(ctx, buf, len) HMAC_Update(ctx, buf, len)
#define HMAC_finish(ctx, dig, dlen) \
    HMAC_Final(ctx, dig, &dlen);    \
    HMAC_CTX_free(ctx)
#else
#define HMAC_setup(ctx, key, len) \
    HMAC_CTX_init(&ctx);          \
    HMAC_Init_ex(&ctx, key, len, EVP_sha256(), 0)
#define HMAC_crunch(ctx, buf, len) HMAC_Update(&ctx, buf, len)
#define HMAC_finish(ctx, dig, dlen) \
    HMAC_Final(&ctx, dig, &dlen);   \
    HMAC_CTX_cleanup(&ctx)
#endif

namespace
{
    static const unsigned char rtmp_server_ver[4] = {
        0x0D, 0x0E, 0x0A, 0x0D};

    static const unsigned char rtmp_client_ver[4] = {
        0x0C, 0x00, 0x0D, 0x0E};

#define PLAYER_KEY_OPEN_PART_LEN 30

    static const uint8_t rtmp_player_key[] = {
        'G', 'e', 'n', 'u', 'i', 'n', 'e', ' ', 'A', 'd', 'o', 'b', 'e', ' ',
        'F', 'l', 'a', 's', 'h', ' ', 'P', 'l', 'a', 'y', 'e', 'r', ' ', '0', '0', '1',

        0xF0, 0xEE, 0xC2, 0x4A, 0x80, 0x68, 0xBE, 0xE8, 0x2E, 0x00, 0xD0, 0xD1, 0x02,
        0x9E, 0x7E, 0x57, 0x6E, 0xEC, 0x5D, 0x2D, 0x29, 0x80, 0x6F, 0xAB, 0x93, 0xB8,
        0xE6, 0x36, 0xCF, 0xEB, 0x31, 0xAE};

#define SERVER_KEY_OPEN_PART_LEN 36
    static const uint8_t rtmp_server_key[] = {
        'G', 'e', 'n', 'u', 'i', 'n', 'e', ' ', 'A', 'd', 'o', 'b', 'e', ' ',
        'F', 'l', 'a', 's', 'h', ' ', 'M', 'e', 'd', 'i', 'a', ' ',
        'S', 'e', 'r', 'v', 'e', 'r', ' ', '0', '0', '1',

        0xF0, 0xEE, 0xC2, 0x4A, 0x80, 0x68, 0xBE, 0xE8, 0x2E, 0x00, 0xD0, 0xD1, 0x02,
        0x9E, 0x7E, 0x57, 0x6E, 0xEC, 0x5D, 0x2D, 0x29, 0x80, 0x6F, 0xAB, 0x93, 0xB8,
        0xE6, 0x36, 0xCF, 0xEB, 0x31, 0xAE};

    void CalculateDigest(const uint8_t *src, int len, int gap, const uint8_t *key, int keylen, uint8_t *dst)
    {
        uint32_t digestLen = 0;
#if OPENSSL_VERSION_NUMBER > 0x10100000L
        HMAC_CTX *ctx;
#else
        HAMC_CTX ctx;
#endif
        HMAC_setup(ctx, key, keylen);
        if (gap <= 0)
        {
            HMAC_crunch(ctx, src, len);
        }
        else
        {
            HMAC_crunch(ctx, src, gap);
            HMAC_crunch(ctx, src + gap + SHA256_DIGEST_LENGTH, len - gap - SHA256_DIGEST_LENGTH);
        }

        HMAC_finish(ctx, dst, digestLen);
    }

    bool VerifyDigest(uint8_t *buf, int digest_pos, const uint8_t *key, size_t keyLen)
    {
        uint8_t digest[SHA256_DIGEST_LENGTH];
        CalculateDigest(buf, 1536, digest_pos, key, keyLen, digest);

        return memcmp(&buf[digest_pos], digest, SHA256_DIGEST_LENGTH);
    }

    int32_t GetDigestOffset(const uint8_t *buf, int off, int mod_val)
    {
        uint32_t offset = 0;
        const uint8_t *ptr = reinterpret_cast<const uint8_t *>(buf + off);
        uint32_t res;

        offset = ptr[0] + ptr[1] + ptr[2] + ptr[3];
        res = (offset % mod_val) + (off + 4);
        return res;
    }
}

using namespace wyan::rtmp;
using namespace wyan::timer;

RtmpHandShake::RtmpHandShake(const TcpConnectionPtr &conn, bool client) : connection_(conn), is_client_(client)
{
}

void RtmpHandShake::Start()
{
    CreateC1S1();
    if (is_client_)
    {
        state_ = kHandShakePostC0C1;
        SendC1S1();
    }
    else
    {
        state_ = kHandShakeWaitC0C1;
    }
}

int32_t RtmpHandShake::HandShake(MsgBuffer &buf)
{
    switch (state_)
    {
    case kHandShakeWaitC0C1:
    {
        if (buf.ReadableBytes() < 1537)
        {
            return 1;
        }
        RTMP_TRACE << "host: " << connection_->PeerAddr().ToIpPort() << " ,Recv C0C1.\n";
        auto offset = CheckC1S1(buf.Peek(), 1537);
        if (offset >= 0)
        {
            CreateC2S2(buf.Peek() + 1, 1536, offset);
            buf.Retrieve(1537);
            state_ = kHandShakePostS0S1;
            SendC1S1();
        }
        else
        {
            RTMP_TRACE << "host: " << connection_->PeerAddr().ToIpPort() << ",check C0C1 failed\n";
            return -1;
        }
        break;
    }
    case kHandShakePostC2:
    {
        if (buf.ReadableBytes() < 1536)
        {
            return 1;
        }
        RTMP_TRACE << "host: " << connection_->PeerAddr().ToIpPort() << ", Recv C2.\n";
        if (CheckC2S2(buf.Peek(), 1536))
        {
            buf.Retrieve(1536);
            RTMP_TRACE << "host: " << connection_->PeerAddr().ToIpPort() << " , handshake done.\n";
            state_ = kHandShakwDone;
        }
        else
        {
            RTMP_TRACE << "host: " << connection_->PeerAddr().ToIpPort() << " , check C2 failed.\n";
            return -1;
        }
        break;
    }
    case kHandShakeWaitS0S1:
    {
        if (buf.ReadableBytes() < 1537)
        {
            return 1;
        }

        RTMP_TRACE << "host: " << connection_->PeerAddr().ToIpPort() << ",Recv SOS1.\n";
        auto offset = CheckC1S1(buf.Peek(), 1537);
        if (offset >= 0)
        {
            CreateC2S2(buf.Peek() + 1, 1536, offset);
            buf.Retrieve(1537);
            if (buf.ReadableBytes() == 1536)
            {
                state_ = kHandShakeDoning;
                SendC2S2();
                return 2;
            }
            else
            {
                state_ = kHandShakePostC2;
                SendC2S2();
            }
        }
        else
        {
            RTMP_TRACE << "host: " << connection_->PeerAddr().ToIpPort() << ", check S0S1 failed.\n";
            return -1;
        }
        break;
    }
    }

    return 1;
}

void RtmpHandShake::WriteComplete()
{
    switch (state_)
    {
        case kHandShakePostS0S1:
        {
            RTMP_TRACE << "host: " << connection_->PeerAddr().ToIpPort() << ",Post S0S1.\n";
            state_ = kHandShakePostS2;
            SendC2S2();
            break;
        }
        case kHandShakePostS2:
        {
            RTMP_TRACE << "host: " << connection_->PeerAddr().ToIpPort() << ", POost S2.\n";
            state_ = kHandShakePostC2;
            break;
        }
        case kHandShakePostC0C1:
        {
            RTMP_TRACE << "Host:" << connection_->PeerAddr().ToIpPort() << ", Post C0C1.\n";
            state_ = kHandShakeWaitS0S1;
            break;
        }
        case kHandShakePostC2:
        {
            RTMP_TRACE << "host: " << connection_->PeerAddr().ToIpPort() << ", Post C2.done.\n";
            state_ = kHandShakwDone;
            break;
        }
        case kHandShakeDoning:
        {
            RTMP_TRACE << "host: " << connection_->PeerAddr().ToIpPort() << ", Post C2.done.\n";
            state_ = kHandShakwDone;
            break;
        }
    }
}

uint8_t RtmpHandShake::GenRandom()
{
    std::mt19937 mt{std::random_device{}()};
    std::uniform_int_distribution<> rand(0, 256);
    return rand(mt) % 256;
}
void RtmpHandShake::CreateC1S1()
{
    for (int i = 0; i < kRtmpHandShakePacketSize + 1; i++)
    {
        C1S1_[i] = GenRandom();
    }

    C1S1_[0] = '\x03';
    memset(C1S1_ + 1, 0x00, 4);

    if (!is_complex_handshake_)
    {
        memset(C1S1_ + 5, 0x00, 4);
    }
    else
    {
        auto offset = GetDigestOffset(C1S1_ + 1, 8, 728);
        uint8_t *data = C1S1_ + 1 + offset;
        if (is_client_)
        {
            memcpy(C1S1_ + 5, rtmp_client_ver, 4);
            CalculateDigest(C1S1_ + 1, kRtmpHandShakePacketSize, offset, rtmp_player_key, PLAYER_KEY_OPEN_PART_LEN, data);
        }
        else
        {
            memcpy(C1S1_ + 5, rtmp_server_ver, 4);
            CalculateDigest(C1S1_ + 1, kRtmpHandShakePacketSize, offset, rtmp_server_key, PLAYER_KEY_OPEN_PART_LEN, data);
        }
        memcpy(digest_, data, SHA256_DIGEST_LENGTH);
    }
}
int32_t RtmpHandShake::CheckC1S1(const char *data, int bytes)
{
    if (bytes != 1537)
    {
        RTMP_ERROR << "expected c1s1, len=" << bytes;
        return -1;
    }

    if (data[0] != '\x03')
    {
        RTMP_ERROR << "unexpected c1s1, ver=" << data[0];
        return -1;
    }

    uint32_t *version = (uint32_t *)(data + 5);
    if (*version == 0)
    {
        is_complex_handshake_ = false;
        return 0;
    }

    int32_t offset = -1;
    if (is_complex_handshake_)
    {
        uint8_t *handshake = (uint8_t *)(data + 1);
        offset = GetDigestOffset(handshake, 8, 728);
        if (is_client_)
        {
            if (!VerifyDigest(handshake, offset, rtmp_server_key, SERVER_KEY_OPEN_PART_LEN))
            {
                offset = GetDigestOffset(handshake, 772, 728);
                if (!VerifyDigest(handshake, offset, rtmp_server_key, SERVER_KEY_OPEN_PART_LEN))
                {
                    return -1;
                }
            }
            else
            {
                if (!VerifyDigest(handshake, offset, rtmp_player_key, PLAYER_KEY_OPEN_PART_LEN))
                {
                    offset = GetDigestOffset(handshake, 772, 728);
                    if (!VerifyDigest(handshake, offset, rtmp_player_key, PLAYER_KEY_OPEN_PART_LEN))
                    {
                        return -1;
                    }
                }
            }
        }
    }
    return offset;
}
void RtmpHandShake::SendC1S1()
{
    connection_->Send((const char *)C1S1_, 1537);
}
void RtmpHandShake::CreateC2S2(const char *data, int bytes, int offset)
{
    for (int i = 0; i < kRtmpHandShakePacketSize; i++)
    {
        C2S2_[i] = GenRandom();
    }
    memcpy(C2S2_, data, 8);

    auto timestamp = TTime::Now();
    char *t = (char *)&timestamp;
    C2S2_[3] = t[0];
    C2S2_[2] = t[1];
    C2S2_[1] = t[2];
    C2S2_[0] = t[3];

    if (is_complex_handshake_)
    {
        uint8_t digest[32];
        if (is_client_)
        {
            CalculateDigest(digest_, 32, 0, rtmp_player_key, sizeof(rtmp_player_key), digest);
        }
        else
        {
            CalculateDigest(digest_, 32, 0, rtmp_server_key, sizeof(rtmp_server_key), digest);
        }
        CalculateDigest(C2S2_, kRtmpHandShakePacketSize - 32, 0, digest, 32, &C2S2_[kRtmpHandShakePacketSize - 32]);
    }
}
void RtmpHandShake::SendC2S2()
{
    connection_->Send((const char *)C2S2_, kRtmpHandShakePacketSize);
}
bool RtmpHandShake::CheckC2S2(const char *data, int bytes)
{
    return true;
}
