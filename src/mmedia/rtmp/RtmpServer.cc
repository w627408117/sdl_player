#include "mmedia/rtmp/RtmpServer.h"
#include "mmedia/base/MMediaLog.h"
#include "mmedia/rtmp/RtmpHandShake.h"

using namespace wyan::net;
using namespace wyan::rtmp;
using namespace wyan::mmedia;

RtmpServer::RtmpServer(EventLoop *loop, const InetAddress &local, RtmpHandler *handler) : TcpServer(loop, local), rtmp_handler_(handler)
{
}
RtmpServer::~RtmpServer()
{
    Stop();
}

void RtmpServer::Start()
{
    TcpServer::SetActiveCallback(std::bind(&RtmpServer::OnActive, this, std::placeholders::_1));
    TcpServer::SetDestroyConnectionCallback(std::bind(&RtmpServer::OnDestoryed, this, std::placeholders::_1));
    TcpServer::SetNewConnectionCallback(std::bind(&RtmpServer::OnNewConnection, this, std::placeholders::_1));
    TcpServer::SetWriteCompleteCallback(std::bind(&RtmpServer::OnWriteComplete, this, std::placeholders::_1));
    TcpServer::SetMessageCallback(std::bind(&RtmpServer::OnMessage, this, std::placeholders::_1, std::placeholders::_2));
    TcpServer::Start();
}
void RtmpServer::Stop()
{
    TcpServer::Stop();
}

void RtmpServer::OnNewConnection(const TcpConnectionPtr &conn)
{
    if(rtmp_handler_)
    {
        rtmp_handler_->OnNewConnection(conn);
    }
    RtmpHandShakePtr shake = std::make_shared<RtmpHandShake>(conn);
    conn->SetContext(kRtmpContext, shake);
    shake->Start();
}
void RtmpServer::OnDestoryed(const TcpConnectionPtr &conn)
{
    if(rtmp_handler_)
    {
        rtmp_handler_->OnConnectionDestroy(conn);
    }
    conn->ClearContext(kRtmpContext);
}
void RtmpServer::OnMessage(const TcpConnectionPtr &conn, MsgBuffer &buf)
{
    RtmpHandShakePtr shake = conn->GetContext<RtmpHandShake>(kRtmpContext);
    if(shake)
    {
        int ret = shake->HandShake(buf);
        if(ret == 0)
        {
            RTMP_TRACE << "host: " << conn->PeerAddr().ToIpPort() << " handshake success. ";
        }
        else if (ret == -1)
        {
            conn->ForceClose();
        }
    }
}
void RtmpServer::OnWriteComplete(const ConnectionPtr &conn)
{
    RtmpHandShakePtr shake = conn->GetContext<RtmpHandShake>(kRtmpContext);
    if(shake)
    {
        shake->WriteComplete();
    }
}
void RtmpServer::OnActive(const ConnectionPtr &conn)
{
    if(rtmp_handler_)
    {
        rtmp_handler_->OnActive(conn);
    }
}