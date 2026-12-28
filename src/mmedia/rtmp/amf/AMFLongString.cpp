#include "mmedia/rtmp/amf/AMFLongString.h"
#include "mmedia/base/MMediaLog.h"
#include "mmedia/base/BytesReader.h"
using namespace wyan::rtmp;
using namespace wyan::mmedia;

AMFLongString::AMFLongString(const std::string &name)
:AMFAny(name)
{

}
AMFLongString::AMFLongString()
{

}
AMFLongString::~AMFLongString()
{

}

int AMFLongString::Decode(const char *data, int size,bool has)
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
    string_.assign(data+2,len);
    return len + 2;
}
bool AMFLongString::IsString()
{
    return true;
}
const std::string& AMFLongString::String()
{
    return string_;
}
void AMFLongString::Dump() const
{
    RTMP_TRACE << "LongString: " << string_;
}