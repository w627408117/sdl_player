#pragma once

#include <memory>
#include <string>
#include <cstdint>

namespace wyan
{
    namespace rtmp
    {
        enum AMFDataType
        { 
            kAMFNumber = 0, 
            kAMFBoolean, 
            kAMFString, 
            kAMFObject,
            kAMFMovieClip,		/* reserved, not used */
            kAMFNull, 
            kAMFUndefined, 
            kAMFReference, 
            kAMFEcmaArray, 
            kAMFObjectEnd,
            kAMStrictArray, 
            kAMFDate, 
            kAMFLongString, 
            kAMFUnsupported,
            kAMFRecordset,		/* reserved, not used */
            kAMFXMLDoc, 
            kAMFTypedObject,
            kAMFAvmplus,		/* switch to AMF3 */
            kAMFInvalid = 0xff,
        };

        class AMFObject;
        using AMFObjectPtr = std::shared_ptr<AMFObject>;
        class AMFAny:public std::enable_shared_from_this<AMFAny>
        {
        public:
            AMFAny(const std::string &name);
            AMFAny();
            virtual ~AMFAny();

            virtual int Decode(const char *data, int size,bool has=false) = 0;
            virtual const std::string &String();
            virtual bool Boolean();
            virtual double Number();
            virtual double Date();
            virtual AMFObjectPtr Object();

            virtual bool IsString();
            virtual bool IsNumber();
            virtual bool IsBoolean();
            virtual bool IsDate();
            virtual bool IsObject();

            virtual void Dump() const = 0;
            const std::string &Name() const;
            virtual int32_t Count() const;

        protected:
            static std::string DecodeString(const char *data);
            std::string name_;
        };
    }
}