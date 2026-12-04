#include "Base.h"

#include <float.h>
#include <stdio.h>
#include <string.h>

using log_space::Status;

void LoggerBase::setLogType(bool csvMode) { csv = csvMode; }
bool LoggerBase::getLogType() { return csv; }
bool LoggerBase::isConnected() { return _isConnected; }

size_t LoggerBase::pendingBytes() const
{
    return buffIndex + (tailCommitted ? messageIndex - tailOffset : 0);
}

void LoggerBase::discardPending()
{
    buffIndex = messageIndex = tailOffset = 0;
    tailCommitted = false;
    fieldError = status = Status::Ok;
}

void LoggerBase::resetMessageIndex()
{
    stageTail();
    if (tailCommitted)
    {
        status = Status::WouldBlock;
        return;
    }
    messageIndex = 0;
    fieldError = status = Status::Ok;
}

uint16_t LoggerBase::calculateChecksum()
{
    uint16_t sum = 0;
    const auto* bytes = reinterpret_cast<const uint8_t*>(message);
    size_t remaining = messageIndex;
    while (remaining >= 4)
    {
        sum += bytes[0] + bytes[1] + bytes[2] + bytes[3];
        bytes += 4;
        remaining -= 4;
    }
    while (remaining != 0)
    {
        sum += *bytes++;
        --remaining;
    }
    return static_cast<uint16_t>(~sum);
}

size_t LoggerBase::stageBytes(size_t offset)
{
    const size_t free = sizeof(buff) - buffIndex;
    const size_t remaining = messageIndex - offset;
    const size_t count = remaining < free ? remaining : free;
    memcpy(buff + buffIndex, message + offset, count);
    buffIndex += count;
    return count;
}

void LoggerBase::stageTail()
{
    if (!tailCommitted)
        return;

    tailOffset += stageBytes(tailOffset);
    if (tailOffset == messageIndex)
    {
        tailCommitted = false;
        tailOffset = messageIndex = 0;
    }
}

void LoggerBase::consumePrefix(size_t count)
{
    memmove(buff, buff + count, buffIndex);
}

int16_t LoggerBase::cpyMessageToBuff(int startIndex)
{
    if (!_isConnected)
    {
        status = Status::NotConnected;
        return 0;
    }
    if (!editable())
        return 0;
    if (startIndex < 0 || static_cast<size_t>(startIndex) > messageIndex)
    {
        status = Status::InvalidArgument;
        return 0;
    }
    const size_t copied = stageBytes(static_cast<size_t>(startIndex));
    status = static_cast<size_t>(startIndex) + copied == messageIndex ? Status::Ok : Status::WouldBlock;
    return static_cast<int16_t>(copied);
}

bool LoggerBase::commitMessage()
{
    if (!_isConnected)
    {
        status = Status::NotConnected;
        return false;
    }

    stageTail();
    if (!editable())
        return false;
    if (messageIndex == 0)
    {
        status = Status::EmptyRecord;
        return false;
    }

    const size_t queued = stageBytes(0);
    if (queued == messageIndex)
        messageIndex = 0;
    else
    {
        tailCommitted = true;
        tailOffset = queued;
    }
    status = Status::Ok;
    return true;
}

bool LoggerBase::finishUpMessage()
{
    if (tailCommitted)
    {
        stageTail();
        if (tailCommitted)
        {
            // A previous record was accepted but could not be fully staged.
            // Retry its full block before reporting that no new draft was committed.
            flushForSpace();
            stageTail();
            if (status == Status::Ok)
                status = Status::WouldBlock;
            return true;
        }
    }
    if (!commitMessage() || !tailCommitted)
        return false;

    flushForSpace();
    stageTail();
    return true;
}

bool LoggerBase::rejectField(Status reason)
{
    if (fieldError == Status::Ok)
        fieldError = reason;
    status = fieldError;
    return false;
}

bool LoggerBase::editable()
{
    if (tailCommitted)
        return rejectField(Status::WouldBlock);
    if (fieldError != Status::Ok)
    {
        status = fieldError;
        return false;
    }
    return true;
}

bool LoggerBase::addBytes(const void* data, size_t len)
{
    if (!editable())
        return false;
    if (!data && len != 0)
        return rejectField(Status::InvalidArgument);
    if (len > sizeof(message) - messageIndex)
        return rejectField(Status::RecordTooLong);

    if (len != 0)
    {
        memcpy(message + messageIndex, data, len);
        messageIndex += len;
    }
    status = Status::Ok;
    return true;
}

bool LoggerBase::addMessageFieldPtr(uint8_t* val, const uint16_t& len) { return addBytes(val, len); }
bool LoggerBase::addMessageFieldPtr(const char* val, const uint16_t& len) { return addBytes(val, len); }

bool LoggerBase::addDoubleStrMessageField(const double& val, const int16_t& decimals, const int16_t& width)
{
    if (!editable())
        return false;
    if (decimals < 0 || decimals >= static_cast<int>(sizeof(field)) ||
        width <= -static_cast<int>(sizeof(field)) || width >= static_cast<int>(sizeof(field)))
        return rejectField(Status::InvalidArgument);

#if defined(__AVR__)
    // AVR's normal printf lacks float conversion. Bound dtostrf using the largest
    // finite value's digit count plus sign, point, and a conservative carry digit.
    if (decimals + DBL_MAX_10_EXP + 4 >= static_cast<int>(sizeof(field)))
        return rejectField(Status::FieldTooLong);
    dtostrf(val, static_cast<signed char>(width), static_cast<unsigned char>(decimals), field);
    const int length = static_cast<int>(strlen(field));
#else
    const int length = snprintf(field, sizeof(field), "%*.*f", static_cast<int>(width),
                                static_cast<int>(decimals), val);
#endif
    if (length < 0 || static_cast<size_t>(length) >= sizeof(field))
        return rejectField(Status::FieldTooLong);
    return addBytes(field, static_cast<size_t>(length));
}

bool LoggerBase::formatUInt(uint32_t value, int radix, bool negative)
{
    if (!editable())
        return false;
    if (radix < 2 || radix > 36)
        return rejectField(Status::InvalidArgument);

    static const char digits[] = "0123456789abcdefghijklmnopqrstuvwxyz";
    char* const end = field + sizeof(field);
    char* first = end;
    const uint32_t base = static_cast<uint32_t>(radix);
    do
    {
        *--first = digits[value % base];
        value /= base;
    } while (value != 0);
    if (negative)
        *--first = '-';
    return addBytes(first, static_cast<size_t>(end - first));
}

bool LoggerBase::addIntStrMessageField(const int32_t& val, const int16_t& radix)
{
    const bool negative = val < 0 && radix == 10;
    const uint32_t bits = static_cast<uint32_t>(val);
    return formatUInt(negative ? uint32_t(0) - bits : bits, radix, negative);
}

bool LoggerBase::addUIntStrMessageField(const uint32_t& val, const int16_t& radix)
{
    return formatUInt(val, radix, false);
}

bool LoggerBase::addDelimiter() { return addMessageField(','); }
bool LoggerBase::addNewline() { return addMessageField('\n'); }

bool LoggerBase::addChecksumMessageField()
{
    if (!editable())
        return false;
    const uint16_t checksum = calculateChecksum();
    return csv ? formatUInt(checksum, 10, false) : addMessageField(checksum);
}

bool LoggerBase::addCsvText(const char* text)
{
    if (!editable())
        return false;
    if (!text)
        return rejectField(Status::InvalidArgument);

    const size_t remaining = sizeof(message) - messageIndex;
    size_t length = 0;
    size_t extra = 0;
    bool quoted = false;
    while (text[length] != '\0')
    {
        if (length == remaining)
            return rejectField(Status::RecordTooLong);
        const char byte = text[length++];
        if (byte == '"')
            ++extra;
        if (byte == '"' || byte == ',' || byte == '\r' || byte == '\n')
            quoted = true;
    }

    if (!quoted)
        return addBytes(text, length);
    if (length + extra + 2 > remaining)
        return rejectField(Status::RecordTooLong);

    char* dest = message + messageIndex;
    *dest++ = '"';
    for (size_t i = 0; i < length; ++i)
    {
        const char byte = text[i];
        *dest++ = byte;
        if (byte == '"')
            *dest++ = '"';
    }
    *dest++ = '"';
    messageIndex += length + extra + 2;
    status = Status::Ok;
    return true;
}
