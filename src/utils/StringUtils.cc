#include "utils/StringUtils.h"

using namespace wyan::base;

bool StringUtils::StartsWith(const std::string &s, const std::string &sub)
{
    if (sub.empty())
    {
        return true;
    }

    if (s.empty())
    {
        return true;
    }

    auto len = sub.size();
    auto slen = s.size();

    if (len > slen)
    {
        return false;
    }

    return s.compare(0, len, sub) == 0;
}

bool StringUtils::EndsWith(const std::string &s, const std::string &sub)
{
    if (sub.empty())
    {
        return true;
    }

    if (s.empty())
    {
        return false;
    }

    auto len = sub.size();
    auto slen = s.size();

    if (len > slen)
    {
        return false;
    }

    return s.compare(slen - len, len, sub) == 0;
}

std::vector<std::string> StringUtils::SplitString(const std::string &s, const std::string &delimiter, bool acceptEmptyString = false)
{
    if (delimiter.empty())
    {
        return std::vector<std::string>{};
    }

    std::vector<std::string> v;
    size_t last = 0;
    size_t next = 0;

    while ((next = s.find(delimiter, last)) != std::string::npos)
    {
        if (next > last || acceptEmptyString)
        {
            v.push_back(s.substr(last, next - last));
        }
        last = next + delimiter.length();
    }

    if(s.length() > last || acceptEmptyString) {
        v.push_back(s.substr(last));
    }

    return v;
}