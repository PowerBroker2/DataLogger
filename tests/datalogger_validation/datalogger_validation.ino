#include <DataLogger.h>
#include <float.h>
#include <string.h>

using log_space::Status;

namespace
{
unsigned int failures;
uint8_t captureBytes[1050];
uint8_t record[log_space::MAX_MESSAGE_LEN];

void check(bool passed, const char* name)
{
    if (passed)
        return;
    ++failures;
    Serial.print("FAIL ");
    Serial.println(name);
}

class Capture : public Stream
{
public:
    size_t write(uint8_t value) override { return write(&value, 1); }

    size_t write(const uint8_t* data, size_t len) override
    {
        ++calls;
        if (invalidCount)
            return len + 1;
        const size_t accepted = len < limit ? len : limit;
        if (accepted > sizeof(captureBytes) - count)
            return 0;
        memcpy(captureBytes + count, data, accepted);
        count += accepted;
        return accepted;
    }

    int available() override { return 0; }
    int read() override { return -1; }
    int peek() override { return -1; }
    void flush() override {}

    size_t limit = sizeof(captureBytes);
    size_t count = 0;
    unsigned int calls = 0;
    bool invalidCount = false;
};

bool filled(size_t offset, size_t count, uint8_t value)
{
    for (size_t i = 0; i < count; ++i)
        if (captureBytes[offset + i] != value)
            return false;
    return true;
}

void testStreamQueue()
{
    Capture out;
    StreamLogger logger;
    check(logger.flush() == 0 && logger.lastStatus() == Status::NotConnected, "disconnected flush");
    check(logger.beginChecked(out), "begin capture");
    check(!logger.commitMessage() && logger.lastStatus() == Status::EmptyRecord, "empty record");

    memset(record, 'A', sizeof(record));
    check(logger.addBytes(record, sizeof(record)) && logger.commitMessage(), "first maximum record");
    memset(record, 'B', sizeof(record));
    check(logger.addBytes(record, sizeof(record)) && logger.commitMessage() &&
          logger.pendingBytes() == 1000 && out.calls == 0, "commit queues across the boundary without I/O");

    out.limit = 100;
    check(logger.flush() == 100 && logger.pendingBytes() == 900 &&
          logger.lastStatus() == Status::ShortWrite, "short write counts and retains suffix");
    logger.resetMessageIndex();
    check(logger.lastStatus() == Status::WouldBlock && !logger.addNewline() &&
          logger.pendingBytes() == 900, "draft buffer cannot overwrite a committed tail");

    Capture replacement;
    out.limit = 0;
    check(!logger.beginChecked(replacement) && logger.isConnected() && logger.pendingBytes() == 900 &&
          logger.lastStatus() == Status::WriteFailed, "failed reattach preserves destination and queue");
    out.invalidCount = true;
    check(logger.flush() == 0 && logger.pendingBytes() == 900, "invalid sink count cannot consume bytes");
    out.invalidCount = false;

    out.limit = sizeof(captureBytes);
    check(logger.flush() == 900 && logger.pendingBytes() == 0 && out.count == 1000 &&
          filled(0, 500, 'A') && filled(500, 500, 'B'), "retry preserves exact record order and bytes");
    check(!logger.addNewline(), "failed draft requires a reset");
    logger.resetMessageIndex();
    check(logger.addMessageField('Z') && logger.commitMessage(), "logger can resume after a failed draft");
    check(logger.endChecked() && !logger.isConnected() && out.count == 1001 && captureBytes[1000] == 'Z',
          "checked end drains final partial block");
}

void testLegacyCompletion()
{
    Capture out;
    StreamLogger logger;
    logger.begin(out);
    memset(record, 'L', sizeof(record));
    check(logger.addBytes(record, sizeof(record)) && !logger.finishUpMessage() &&
          logger.lastStatus() == Status::Ok && out.calls == 0, "legacy completion reports no drain");

    memset(record, 'T', 30);
    check(logger.addBytes(record, 30) && logger.finishUpMessage() && out.count == 512 &&
          logger.pendingBytes() == 18, "legacy completion writes a full block and queues tail");
    check(logger.endChecked() && out.count == 530 && filled(0, 500, 'L') &&
          filled(500, 30, 'T'), "ending legacy session preserves spill bytes");

    out.count = 0;
    logger.begin(out);
    memset(record, 'L', sizeof(record));
    check(logger.addBytes(record, sizeof(record)) && !logger.finishUpMessage(), "queue legacy prefix");
    out.limit = 0;
    memset(record, 'T', sizeof(record));
    check(logger.addBytes(record, sizeof(record)) && logger.finishUpMessage() &&
          logger.lastStatus() == Status::WriteFailed, "legacy drain reports blocked sink");
    out.limit = sizeof(captureBytes);
    check(logger.finishUpMessage() && logger.lastStatus() == Status::WouldBlock &&
          logger.pendingBytes() == 488, "legacy completion retries already-committed data");
    check(logger.endChecked() && out.count == 1000 && filled(0, 500, 'L') && filled(500, 500, 'T'),
          "legacy retry does not duplicate a record");
}

void testFormatting()
{
    Capture out;
    StreamLogger logger;
    logger.begin(out);
    check(logger.addIntStrMessageField(INT32_MIN) && logger.addDelimiter() &&
          logger.addUIntStrMessageField(UINT32_MAX, 16) && logger.addDelimiter() &&
          logger.addDoubleStrMessageField(16777217.25, 2) && logger.addDelimiter() &&
          logger.addCsvText("a,\"b\"\n") && logger.addNewline() && logger.commitMessage(),
          "CSV numeric, double and escaped text fields");
    const char expected[] = "-2147483648,ffffffff,16777217.25,\"a,\"\"b\"\"\n\"\n";
    check(logger.flush() == sizeof(expected) - 1 && memcmp(captureBytes, expected, sizeof(expected) - 1) == 0,
          "exact CSV bytes");

    logger.setLogType(log_space::BINARY);
    const auto preamble = log_space::PREAMBLE;
    const uint8_t value = 7;
    const uint16_t checksum = static_cast<uint16_t>(~uint16_t(0x0D + 0x0A + 7));
    check(logger.addMessageField(preamble) && logger.addMessageField(value) &&
          logger.calculateChecksum() == checksum && logger.addChecksumMessageField() && logger.commitMessage(),
          "legacy binary checksum");
    const uint8_t expectedBinary[] = {0x0D, 0x0A, 7, static_cast<uint8_t>(checksum),
                                      static_cast<uint8_t>(checksum >> 8)};
    check(logger.flush() == sizeof(expectedBinary) &&
          memcmp(captureBytes + sizeof(expected) - 1, expectedBinary, sizeof(expectedBinary)) == 0,
          "exact legacy frame bytes");
    memset(record, 0xFF, sizeof(record));
    check(logger.addBytes(record, sizeof(record)) &&
          logger.calculateChecksum() == static_cast<uint16_t>(~(sizeof(record) * 255u)),
          "checksum wraps at 16 bits for maximum-length records");
    logger.resetMessageIndex();

    check(!logger.addMessageField(value, 2) && logger.lastStatus() == Status::InvalidArgument &&
          !logger.commitMessage(), "typed field cannot read past its object");
    logger.resetMessageIndex();
    check(!logger.addBytes(nullptr, 1) && !logger.commitMessage(), "null source poisons draft");
    logger.resetMessageIndex();
    check(!logger.addUIntStrMessageField(5, 1) && !logger.commitMessage(), "invalid radix");
    logger.resetMessageIndex();
    check(!logger.addDoubleStrMessageField(DBL_MAX) && logger.lastStatus() == Status::FieldTooLong,
          "float text overflow is bounded");
    logger.resetMessageIndex();
    check(logger.addBytes(record, sizeof(record)) && !logger.addNewline() &&
          !logger.commitMessage() && logger.lastStatus() == Status::RecordTooLong &&
          logger.pendingBytes() == 0, "overlong record cannot leak a prefix");

    logger.resetMessageIndex();
    logger.addMessageField(value);
    check(logger.cpyMessageToBuff(-1) == 0 && logger.cpyMessageToBuff(2) == 0 &&
          logger.pendingBytes() == 0, "legacy copy rejects invalid offsets");
    logger.endChecked();
}

void testPaths()
{
    char path[32] = "/logs/";
    check(joinPath(path, "/one.csv", path, sizeof(path)) && strcmp(path, "/logs/one.csv") == 0,
          "in-place base join");
    strcpy(path, "one.csv");
    check(joinPath("/logs", path, path, sizeof(path)) && strcmp(path, "/logs/one.csv") == 0,
          "in-place suffix join");
    char shortPath[5];
    check(!joinPath("logs", "test", shortPath, sizeof(shortPath)) && strcmp(shortPath, "logs") == 0,
          "bounded path truncation");
    check(!joinPath(nullptr, "test", shortPath, sizeof(shortPath)) && shortPath[0] == '\0',
          "null path is safe");
    basename(path, path, sizeof(path));
    check(strcmp(path, "one.csv") == 0, "in-place basename");
    dirname("/logs//file", path, sizeof(path));
    check(strcmp(path, "/logs") == 0, "directory separators");
    dirname("////", path, sizeof(path));
    check(strcmp(path, "/") == 0, "root dirname");
    basename(nullptr, nullptr, 13);
    dirname(nullptr, nullptr, 13);
}

void testSdCard()
{
#if defined(ARDUINO_TEENSY41)
    const SdioConfig config(FIFO_SDIO);
    SdFs filesystem;
    if (!filesystem.begin(config))
    {
        Serial.println("SD: no accessible card; physical write check skipped");
        return;
    }

    char path[32];
    const bool named = findUniqueFileName(filesystem, "/DLTEST.TMP", path, sizeof(path));
    check(named, "find unused SD scratch path");
    if (!named)
        return;
    FsFile reserve;
    const bool reserved = reserve.open(&filesystem, path, O_WRONLY | O_CREAT | O_EXCL);
    check(reserved, "reserve fresh SD scratch file");
    if (!reserved)
        return;
    check(reserve.close(), "close reservation");

    SdLogger logger;
    const bool opened = logger.beginChecked(config, path);
    check(opened, "open physical card");
    if (opened)
    {
        memset(record, 'x', sizeof(record));
        check(logger.addBytes(record, sizeof(record)) && logger.commitMessage() &&
              logger.addBytes(record, 25) && logger.commitMessage() &&
              logger.writePending() == 525 && logger.sync() && logger.endChecked(),
              "physical card write, sync and close");
        check(logger.beginChecked(config, path) && logger.addMessageField('Y') &&
              logger.commitMessage() && logger.endChecked(), "physical append and buffered shutdown");
    }

    const bool reopened = filesystem.begin(config) && reserve.open(&filesystem, path, O_RDONLY);
    check(reopened, "read back physical card");
    if (reopened)
    {
        bool content = reserve.fileSize() == 526;
        for (unsigned int i = 0; i < 525; ++i)
            content = reserve.read() == 'x' && content;
        check(reserve.read() == 'Y' && content, "physical SD data and length");
        reserve.close();
        check(filesystem.remove(path), "remove exact validation scratch file");
    }
    Serial.println("SD: physical card verification completed");
#endif
}

#if defined(ARDUINO_TEENSY41)
class CounterStream : public Stream
{
public:
    size_t write(uint8_t) override { ++total; return 1; }
    size_t write(const uint8_t*, size_t len) override { total += len; return len; }
    int available() override { return 0; }
    int read() override { return -1; }
    int peek() override { return -1; }
    void flush() override {}
    uint32_t total = 0;
};

void benchmark()
{
    CounterStream out;
    StreamLogger logger;
    logger.begin(out);
    logger.setLogType(log_space::BINARY);
    constexpr unsigned int count = 10000;
    ARM_DEMCR |= ARM_DEMCR_TRCENA;
    ARM_DWT_CTRL |= ARM_DWT_CTRL_CYCCNTENA;
    uint32_t cycles = 0;
    for (unsigned int i = 0; i < count; ++i)
    {
        if (logger.pendingBytes() > log_space::BUFF_SIZE - 64)
            logger.flush();
        const uint32_t start = ARM_DWT_CYCCNT;
        logger.addBytes(record, 62);
        logger.addChecksumMessageField();
        logger.commitMessage();
        cycles += ARM_DWT_CYCCNT - start;
    }
    logger.endChecked();
    check(out.total == count * 64u, "benchmark byte count");
    Serial.print("64-byte checksummed enqueue, mean cycles: ");
    Serial.println(static_cast<double>(cycles) / count, 2);
}
#endif
}

void setup()
{
    Serial.begin(115200);
}

void loop()
{
    const int command = Serial.read();
    if (command != 't' && command != 's')
        return;
    failures = 0;
    if (command == 's')
        testSdCard();
    else
    {
        testStreamQueue();
        testLegacyCompletion();
        testFormatting();
        testPaths();
#if defined(ARDUINO_TEENSY41)
        benchmark();
#endif
    }
    Serial.print("Failures: ");
    Serial.println(failures);
}
