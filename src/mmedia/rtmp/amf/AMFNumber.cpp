#include "mmedia/rtmp/amf/AMFNumber.h"
#include "mmedia/base/MMediaLog.h"
#include "mmedia/base/BytesReader.h"
using namespace wyan::mmedia;
using namespace wyan::rtmp;

AMFNumber::AMFNumber(const std::string &name)
:AMFAny(name)
{

}
AMFNumber::AMFNumber()
{

}
AMFNumber::~AMFNumber()
{

}

int AMFNumber::Decode(const char *data, int size,bool has)
{
    if(size >= 8)
    {
        number_ = ByteReader::ReadUint64T(data);
        return 8;
    }
    return -1;
}
bool AMFNumber::IsNumber()
{
    return true;
}
double AMFNumber::Number()
{
    return number_;
}
void AMFNumber::Dump() const
{
    RTMP_TRACE << "Number: " << number_;
}