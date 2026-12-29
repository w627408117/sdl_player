#include "mmedia/rtmp/amf/AMFString.h"
#include "mmedia/base/MMediaLog.h"
#include "mmedia/base/BytesReader.h"
using namespace wyan::mmedia;
using namespace wyan::rtmp;

AMFString::AMFString(const std::string &name)
:AMFAny(name)
{

}
AMFString::AMFString()
{

}
AMFString::~AMFString()
{

}

int AMFString::Decode(const char *data, int size,bool has)
{
    if(size < 2)
    {
        return -1;
    }
    auto len = ByteReader::ReadUint16T(data);
    if(len<0 || size < len+2)
    {
        return -1;
    }
    string_ = DecodeString(data);
    return len + 2;
}
bool AMFString::IsString()
{
    return true;
}
const std::string& AMFString::String()
{
    return string_;
}
void AMFString::Dump() const
{
    RTMP_TRACE << "String: " << string_;
}