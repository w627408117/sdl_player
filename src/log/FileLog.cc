#include "log/FileLog.h"
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <iostream>

using namespace wyan::log;

bool FileLog::Open(const std::string &filePath)
{
    file_path_ = filePath;
    int fd = ::open(filePath.c_str(), O_CREAT | O_APPEND | O_WRONLY, DEFFILEMODE);
    if (fd < 0)
    {
        std::cout << "open file log error.path: " << filePath << std::endl;
        return false;
    }
    fd_ = fd;
    return true;
}
size_t FileLog::WriteLog(const std::string &msg)
{
    int fd = fd_ == -1 ? 1 : fd_;
    return ::write(fd, msg.data(), msg.size());
}
void FileLog::Rotate(const std::string &file)
{
    if (file_path_.empty())
    {
        return;
    }

    int ret = ::rename(file_path_.c_str(), file.c_str());
    if (ret != 0)
    {
        std::cerr << "rename failed. old: " << file_path_ << " new: " << file;
        return;
    }

    int fd = ::open(file_path_.c_str(), O_CREAT | O_APPEND | O_WRONLY, DEFFILEMODE);
    if (fd < 0)
    {
        std::cout << "open file log error.path: " << file << std::endl;
        return;
    }
    //关闭原先的fd_文件，进行fd的转移，文件引用计数+1
    ::dup2(fd, fd_);
    //只是减少文件引用计数，为0的时候才会关闭，如果大于0,不会进行关闭的。
    close(fd);
}
void FileLog::SetRotate(RotatType type)
{
    rotate_type_ = type;
}
RotatType FileLog::GetRotateType() const
{
    return rotate_type_;
}
int64_t FileLog::FileSize() const
{
    return ::lseek64(fd_, 0, SEEK_END);
}
std::string FileLog::FilePath() const
{
    return file_path_;
}
