#pragma once

#include <string>
#include <vector>

namespace wyan
{
    namespace utils
    {
        class FileUtils
        {
        public:
            static std::string file_path(const std::string &path);
            static std::string file_name_ext(const std::string &path);
            static std::string file_name(const std::string &path);
            static std::string extension(const std::string &path);
            static std::vector<std::string> split_string(const std::string &s, const std::string &delimiter);
        };
    }
}