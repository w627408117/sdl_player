#include "mmedia/http/HttpClient.h"
#include "mmedia/base/MMediaLog.h"
#include "mmedia/http/HttpContext.h"
#include "network/DnsService.h"

using namespace wyan::net;
using namespace wyan::base;
using namespace wyan::http;

HttpClient::HttpClient(EventLoop *loop, HttpHandler *handler) : loop_(loop), handler_(handler)
{
}

HttpClient::~HttpClient()
{
}

void HttpClient::OnWriteComplete(const TcpConnectionPtr &conn)
{
    auto context = conn->GetContext<HttpContext>(kHttpContext);
    if (context)
    {
        context->WriteComplete(conn);
    }
}

void HttpClient::OnConnection(const TcpConnectionPtr &conn, bool connected)
{
    if (connected)
    {
        auto context = std::make_shared<HttpContext>(conn, handler_);
        conn->SetContext(kHttpContext, context);
        if (is_post_)
        {
            context->PostRequest(request_->MakeHeaders(), out_packet_);
        }
        else
        {
            context->PostRequest(request_->MakeHeaders());
        }
    }
}

void HttpClient::OnMessage(const TcpConnectionPtr &conn, MsgBuffer &buf)
{
    auto context = conn->GetContext<HttpContext>(kHttpContext);
    if(context)
    {
        auto ret = context->Parse(buf);
        if(ret == -1)
        {
            RTMP_ERROR << "message parse error.";
            conn->ForceClose();
        }
    }
}
