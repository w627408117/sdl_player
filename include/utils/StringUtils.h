#pragma once
#include <string>
#include <vector>

namespace wyan
{
    namespace base
    {
        class StringUtils
        {
        public:
            static bool StartsWith(const std::string &s, const std::string &sub);
            static bool EndsWith(const std::string &s, const std::string &sub);

            static std::vector<std::string> SplitString(const std::string &s, const std::string &delimiter, bool acceptEmptyString = false);
        };
    }
}