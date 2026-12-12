#include "utils/FileUtils.h"


using namespace wyan::utils;

static bool is_right_string(const std::string &path)
{
    return !path.empty();
}

std::string FileUtils::file_path(const std::string &path)
{
    if (!is_right_string(path))
    {
        return "";
    }

    auto pos = path.find_last_of("/\\");
    if (pos == std::string::npos)
    {
        return "";
    }
    return path.substr(0, pos);
}

std::string FileUtils::file_name_ext(const std::string &path)
{
    if (!is_right_string(path))
    {
        return "";
    }

    std::string file_name;
    auto pos = path.find_last_of("/\\");
    if (pos != std::string::npos)
    {
        if (pos + 1 < path.size())
        {
            return path.substr(pos + 1);
        }
    }

    return path;
}

std::string FileUtils::file_name(const std::string &path)
{
    if (!is_right_string(path))
    {
        return "";
    }

    std::string file_name = file_name_ext(path);
    auto pos = file_name.find_last_of(".");
    if (pos != std::string::npos)
    {
        if (pos != 0)
        {
            return file_name.substr(0, pos);
        }
    }
    return file_name;
}

std::string FileUtils::extension(const std::string &path)
{
    if (!is_right_string(path))
    {
        return "";
    }

    std::string file_name = file_name_ext(path);
    auto pos = file_name.find_last_of(".");
    if (pos != std::string::npos)
    {
        if (pos != 0 && pos + 1 < file_name.size())
        {
            return file_name.substr(0, pos);
        }
    }
    return "";
}

std::vector<std::string> FileUtils::split_string(const std::string &s, const std::string &delimiter)
{
    if (delimiter.empty())
    {
        return std::vector<std::string>();
    }

    std::vector<std::string> result;
    size_t last = 0;
    size_t next = 0;

    while ((next = s.find(delimiter, last)) != std::string::npos)
    {
        if (next > last)
        {
            result.emplace_back(s.substr(last, next - last));
        }
        last = next + delimiter.size();
    }

    if (last < s.size())
    {
        result.emplace_back(s.substr(last));
    }
    return result;
}