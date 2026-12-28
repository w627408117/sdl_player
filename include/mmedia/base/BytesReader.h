#pragma once
#include <stdint.h>

namespace wyan
{
    namespace mmedia
    {
        class ByteReader 
        {
            public:
                ByteReader() = default;
                ~ByteReader() = default;

                static uint64_t ReadUint64T(const char *data);
                static uint32_t ReadUint32T(const char *data);
                static uint32_t ReadUint24T(const char *data);
                static uint32_t ReadUint16T(const char *data);
                static uint8_t ReadUint8T(const char *data);
        };
    }
}