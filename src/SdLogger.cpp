#include "SdLogger.h"

#include <string.h>

using log_space::Status;

namespace
{
bool copyPath(const char* path, char (&copy)[log_space::MAX_FILE_PATH_LEN + 1])
{
    if (!path)
        return false;
    size_t length = 0;
    while (length < sizeof(copy) && path[length] != '\0')
        ++length;
    if (length == 0 || length == sizeof(copy) || path[length - 1] == '/')
        return false;

    const char* name = strrchr(path, '/');
    name = name ? name + 1 : path;
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
        return false;
    memcpy(copy, path, length + 1);
    return true;
}
}

SdLogger::~SdLogger() { end(); }
void SdLogger::begin(const SdioConfig& config, const char* path) { beginChecked(config, path); }
void SdLogger::end() { endChecked(); }
void SdLogger::setLogFilePath(const char* path) { openLogFile(path); }
char* SdLogger::getLogFilePath() { return filePath; }
void SdLogger::setAppend(bool enabled) { append = enabled; }

template<typename Config>
bool SdLogger::mountAndOpen(const Config& config, const char* path)
{
    char target[sizeof(filePath)];
    if (!copyPath(path, target))
    {
        status = Status::InvalidArgument;
        return false;
    }
    if (!endChecked())
        return false;

    sdReady = sd.begin(config);
    if (!sdReady)
    {
        status = Status::MountFailed;
        return false;
    }
    return openLogFile(target);
}

bool SdLogger::beginChecked(const SdioConfig& config, const char* path) { return mountAndOpen(config, path); }
bool SdLogger::beginChecked(const SdSpiConfig& config, const char* path) { return mountAndOpen(config, path); }

bool SdLogger::openLogFile(const char* path)
{
    char target[sizeof(filePath)];
    if (!copyPath(path, target))
    {
        status = Status::InvalidArgument;
        return false;
    }
    if (!sdReady)
    {
        status = Status::NotConnected;
        return false;
    }

    char directory[sizeof(dirPath)];
    dirname(target, directory, sizeof(directory));
    if (!mkdir(sd, directory))
    {
        status = Status::OpenFailed;
        return false;
    }
    if (!endChecked())
        return false;

    if (!logFile.open(&sd, target, O_WRONLY | O_CREAT | (append ? O_AT_END : O_TRUNC)))
    {
        status = Status::OpenFailed;
        return false;
    }

    strcpy(filePath, target);
    strcpy(dirPath, directory);
    _isConnected = true;
    return true;
}

bool SdLogger::endChecked()
{
    if (_isConnected && !sync())
        return false;
    if (logFile.isOpen() && !logFile.close())
    {
        _isConnected = logFile.isOpen();
        status = Status::CloseFailed;
        return false;
    }

    discardPending();
    _isConnected = false;
    return true;
}

LoggerBase::WriteResult SdLogger::writeFile(const char* data, size_t count)
{
    if (!logFile.isOpen())
        return {0, Status::WriteFailed};

    const uint64_t position = logFile.curPosition();
    logFile.clearWriteError();
    const size_t reported = logFile.write(data, count);
    const bool failed = logFile.getWriteError();
    if (reported == count && !failed)
        return {reported, Status::Ok};

    // SdFat can return zero on failure after advancing through a successful prefix.
    const uint64_t current = logFile.curPosition();
    const uint64_t advanced = current >= position ? current - position : 0;
    if (reported > count || advanced > count)
        return {0, Status::WriteFailed};
    const size_t accepted = reported > advanced ? reported : static_cast<size_t>(advanced);
    return {accepted, failed || accepted == 0 ? Status::WriteFailed : Status::ShortWrite};
}

int SdLogger::flushForSpace()
{
    return drain([this](const char* data, size_t count) { return writeFile(data, count); }, false);
}

int SdLogger::writePending()
{
    return drain([this](const char* data, size_t count) { return writeFile(data, count); }, true);
}

int SdLogger::flush()
{
    const int total = writePending();
    if (status == Status::Ok && (!logFile.isOpen() || !logFile.sync()))
        status = Status::SyncFailed;
    return total;
}

bool SdLogger::sync()
{
    flush();
    return status == Status::Ok;
}
