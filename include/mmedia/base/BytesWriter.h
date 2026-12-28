#pragma once
#include <stdint.h>

namespace wyan
{
    namespace mmedia
    {
        class BytesWriter
        {
            public:
                BytesWriter() = default;
                ~BytesWriter() = default;
                
                static int WriteUint32T(char *buf, uint32_t val);
                static int WriteUint24T(char *buf, uint32_t val);
                static int WriteUint16T(char *buf, uint32_t val);
                static int WriteUint8T(char *buf, uint32_t val);
        };
    }
}