#include "mmedia/rtmp/amf/AMFAny.h"
#include "mmedia/base/MMediaLog.h"
#include "mmedia/base/BytesReader.h"
using namespace wyan::rtmp;
using namespace wyan::mmedia;

namespace
{
    static std::string empty_string;
}

AMFAny::AMFAny(const std::string &name)
:name_(name)
{

}
AMFAny::AMFAny()
{

}
AMFAny::~AMFAny()
{

}

const std::string &AMFAny::String()
{
    if(this->IsString())
    {
        return this->String();
    }
    RTMP_ERROR << "not a String.";
    return empty_string;
}
bool AMFAny::Boolean()
{
    if(this->IsBoolean())
    {
        return this->Boolean();
    }
    RTMP_ERROR << "not a Boolean.";
    return false;
}
double AMFAny::Number()
{
    if(this->IsNumber())
    {
        return this->Number();
    }
    RTMP_ERROR << "not a Number.";
    return 0.0f;
}
double AMFAny::Date()
{
    if(this->IsDate())
    {
        return this->Date();
    }
    RTMP_ERROR << "not a Date.";
    return 0.0f;
}
AMFObjectPtr AMFAny::Object()
{
    if(this->IsObject())
    {
        return this->Object();
    }
    RTMP_ERROR << "not a Object.";
    return AMFObjectPtr();
}
bool AMFAny::IsString()
{
    return false;
}
bool AMFAny::IsNumber()
{
    return false;
}
bool AMFAny::IsBoolean()
{
    return false;
}
bool AMFAny::IsDate()
{
    return false;
}
bool AMFAny::IsObject()
{
    return false;
}

const std::string &AMFAny::Name() const
{
    return name_;
}
int32_t AMFAny::Count() const
{
    return 1;
}

std::string AMFAny::DecodeString(const char *data)
{
    auto len = ByteReader::ReadUint16T(data);
    if(len>0)
    {
        std::string str(data+2,len);
        return str;
    }
    return std::string();
}   