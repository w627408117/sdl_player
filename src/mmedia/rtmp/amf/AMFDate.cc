#include "mmedia/rtmp/amf/AMFDate.h"
#include "mmedia/base/MMediaLog.h"
#include "mmedia/base/BytesReader.h"
using namespace wyan::rtmp;
using namespace wyan::mmedia;

AMFDate::AMFDate(const std::string &name)
:AMFAny(name)
{

}
AMFDate::AMFDate()
{

}
AMFDate::~AMFDate()
{

}

int AMFDate::Decode(const char *data, int size,bool has)
{
    if(size < 10)
    {
        return -1;
    }
    utc_ = ByteReader::ReadUint64T(data);
    data += 8;
    utc_offset_ = ByteReader::ReadUint16T(data);
    return 10;
}
bool AMFDate::IsDate()
{
    return true;
}
double AMFDate::Date()
{
    return utc_;
}
void AMFDate::Dump() const
{
    RTMP_TRACE << "Date: " << utc_ << " , " << utc_offset_;
}