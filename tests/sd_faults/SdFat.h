#pragma once

// Deterministic stand-in for the SdFat operations used by SdLogger.

#include "Arduino.h"
#include <map>
#include <set>
#include <string>

struct SdioConfig {};
struct SdSpiConfig {};
enum { O_RDONLY = 0, O_WRONLY = 1, O_CREAT = 2, O_AT_END = 4, O_TRUNC = 8 };

namespace mock
{
struct State
{
    std::map<std::string, std::string> files;
    std::set<std::string> dirs{"/"};
    bool mount = true;
    bool sync = true;
    bool failWrite = false;
    bool close = true;
    size_t allowance = 1024;
    unsigned int syncCalls = 0;
};
extern State state;
}

class SdFs
{
public:
    template<typename Config> bool begin(const Config&) { return ready = mock::state.mount; }
    int fatType() const { return ready ? 32 : 0; }
    bool exists(const char* path)
    {
        return ready && (mock::state.files.count(path) || mock::state.dirs.count(path));
    }
    bool mkdir(const char* path, bool)
    {
        if (!ready || mock::state.files.count(path))
            return false;
        mock::state.dirs.insert(path);
        return true;
    }

private:
    bool ready = false;
};

class FsFile
{
public:
    bool open(SdFs* sd, const char* path, int flags)
    {
        if (!sd->fatType())
            return false;
        directory = mock::state.dirs.count(path) != 0;
        if (directory && flags != O_RDONLY)
            return false;
        if (!directory && !(flags & O_CREAT) && !mock::state.files.count(path))
            return false;
        target = path;
        opened = true;
        pos = 0;
        if (!directory)
        {
            auto& file = mock::state.files[target];
            if (flags & O_TRUNC)
                file.clear();
            if (flags & O_AT_END)
                pos = file.size();
        }
        return true;
    }
    bool close()
    {
        opened = false;
        return mock::state.close;
    }
    bool isOpen() const { return opened; }
    bool isDir() const { return directory; }
    void clearWriteError() { writeError = false; }
    bool getWriteError() const { return writeError; }
    uint64_t curPosition() const { return pos; }
    bool sync()
    {
        ++mock::state.syncCalls;
        return mock::state.sync;
    }
    size_t write(const char* data, size_t size)
    {
        const size_t accepted = size < mock::state.allowance ? size : mock::state.allowance;
        mock::state.files[target].replace(pos, accepted, data, accepted);
        pos += accepted;
        writeError = mock::state.failWrite;
        return writeError ? 0 : accepted;
    }

private:
    std::string target;
    size_t pos = 0;
    bool opened = false;
    bool directory = false;
    bool writeError = false;
};
