#include "StreamLogger.h"

using log_space::Status;

StreamLogger::~StreamLogger() { end(); }
void StreamLogger::begin(Stream& target) { beginChecked(target); }
void StreamLogger::end() { endChecked(); }

bool StreamLogger::beginChecked(Stream& target)
{
    if (!endChecked())
        return false;
    stream = &target;
    _isConnected = true;
    return true;
}

bool StreamLogger::endChecked()
{
    if (_isConnected)
    {
        flush();
        if (status != Status::Ok)
            return false;
    }

    discardPending();
    stream = nullptr;
    _isConnected = false;
    return true;
}

int StreamLogger::drainStream(bool all)
{
    return drain([this](const char* data, size_t count) -> WriteResult
    {
        return {stream->write(reinterpret_cast<const uint8_t*>(data), count), Status::Ok};
    }, all);
}

int StreamLogger::flush() { return drainStream(true); }
int StreamLogger::flushForSpace() { return drainStream(false); }
