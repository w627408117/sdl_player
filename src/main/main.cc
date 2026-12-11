#include <cstdlib>
#include "timer/TTime.h"
#include "utils/StringUtils.h"
#include <iostream>

void TestTTime()
{
    std::cout << " now:" << wyan::timer::TTime::Now() << std::endl;
    std::cout << " time:" << time(nullptr) << std::endl;
    std::cout << " now ms:" << wyan::timer::TTime::NowMs() << std::endl;
}

void TestString()
{
    const std::string str = "abcdabcd";
    const std::string str1 = "aaaaaa";
    const std::string str2 = "";
    const std::string str3 = "a";
    const std::string str4 = "aa;bb;ac;ad;ae;";
    const std::string str5 = ";;;;;";
    const std::string start = "abc";
    const std::string start1 = "abca";
    const std::string start2 = "";
    const std::string de = ";";

    std::cout << "start: " << start << " str: " << str << " result: " << wyan::base::StringUtils::StartsWith(str, start) << std::endl;
    std::cout << "start1: " << start1 << " str: " << str << " result: " << wyan::base::StringUtils::StartsWith(str, start1) << std::endl;
    std::cout << "start2: " << start2 << " str: " << str << " result: " << wyan::base::StringUtils::StartsWith(str, start2) << std::endl;
    std::cout << "start: " << start << " str1: " << str1 << " result: " << wyan::base::StringUtils::StartsWith(str1, start) << std::endl;
    std::cout << "start:" << start << " str2:" << str2 << " result:" << wyan::base::StringUtils::StartsWith(str2, start) << std::endl;
    std::cout << "start:" << start << " str3:" << str3 << " result:" << wyan::base::StringUtils::StartsWith(str3, start) << std::endl;

    std::cout << "end:" << start << " str:" << str << " result:" << wyan::base::StringUtils::EndsWith(str, start) << std::endl;
    std::cout << "end1:" << start1 << " str:" << str << " result:" << wyan::base::StringUtils::EndsWith(str, start1) << std::endl;
    std::cout << "end2:" << start2 << " str:" << str << " result:" << wyan::base::StringUtils::EndsWith(str, start2) << std::endl;
    std::cout << "end:" << start << " str1:" << str1 << " result:" << wyan::base::StringUtils::EndsWith(str1, start) << std::endl;
    std::cout << "end:" << start << " str2:" << str2 << " result:" << wyan::base::StringUtils::EndsWith(str2, start) << std::endl;
    std::cout << "end:" << start << " str3:" << str3 << " result:" << wyan::base::StringUtils::EndsWith(str3, start) << std::endl;

    std::vector<std::string> list = wyan::base::StringUtils::SplitString(str4, de);
    std::cout << "delimiter:" << de << " str4:" << str4 << " result:" << list.size() << std::endl;

    for (auto v : list)
    {
        std::cout << v << std::endl;
    }

    list = wyan::base::StringUtils::SplitString(str3, de);
    std::cout << "delimiter:" << de << " str3:" << str3 << " result:" << list.size() << std::endl;
    for (auto v : list)
    {
        std::cout << v << std::endl;
    }

    list = wyan::base::StringUtils::SplitString(str2, de);
    std::cout << "delimiter:" << de << " str2:" << str2 << " result:" << list.size() << std::endl;
    for (auto v : list)
    {
        std::cout << v << std::endl;
    }
}

int main()
{
    TestTTime();
    TestString();
    return EXIT_SUCCESS;
}