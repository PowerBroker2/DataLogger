#pragma once

/** @file Base.h
 *  @brief Fixed-memory record formatting and buffering shared by logger sinks.
 */

#include "Utils.h"

/** @brief Formats records and queues them in order for an Arduino storage or stream sink. */
class LoggerBase
{
public:
    /** @brief Construct a disconnected logger with CSV checksum formatting. */
    LoggerBase() = default;
    /** @brief Destroy the base of a logger. Concrete sinks handle session shutdown. */
    virtual ~LoggerBase() = default;

    /** @brief Finish the active session. Concrete loggers expose a checked end method. */
    virtual void end() = 0;

    /** @brief Set how subsequent checksum fields are encoded.
     *  @param csvMode CSV for decimal text, or BINARY for native binary encoding.
     */
    void setLogType(bool csvMode);

    /** @brief Get the configured format.
     *  @return CSV or BINARY.
     */
    bool getLogType();

    /** @brief Check whether a sink is attached.
     *  @return True when a sink is open. A transient write error can leave the sink attached.
     */
    bool isConnected();

    /** @brief Read the most recent operation status.
     *  @return Outcome of the most recent operation that updates status.
     */
    log_space::Status lastStatus() const { return status; }

    /** @brief Count committed bytes that the sink has yet to accept.
     *  @return Output buffer plus any committed tail. Excludes the uncommitted draft.
     */
    size_t pendingBytes() const;

    /** @brief Discard buffered data and the draft, keeping the sink attached.
     *  @details Bytes already accepted by the sink may still be present there.
     */
    void discardPending();

    /** @brief Start a new draft, clearing any field error.
     *  @details If a committed tail still occupies the draft buffer, reports WouldBlock
     *           and preserves it. Call flush() and retry before building the next record.
     */
    void resetMessageIndex();

    /** @brief Compute the legacy complemented additive checksum.
     *  @return Bitwise complement of the unsigned byte sum of the current draft modulo 65536.
     */
    uint16_t calculateChecksum();

    /** @brief Copy part of a draft into available output buffer space.
     *  @param startIndex Offset into the uncommitted draft.
     *  @return Bytes copied, or zero for invalid offsets or when no space is available.
     *  @details Low-level legacy entry point. The caller owns record boundaries when using it.
     */
    int16_t cpyMessageToBuff(int startIndex = 0);

    /** @brief Write committed data and report the sink status.
     *  @return Bytes accepted by the sink in this call.
     */
    virtual int flush() = 0;

    /** @brief Append a decimal floating-point field.
     *  @param val Value to format.
     *  @param numAfterDecimal Number of digits after the decimal point.
     *  @param minStringWidth Minimum width. A negative width left-aligns the field.
     *  @return True if the formatted field was appended.
     */
    bool addDoubleStrMessageField(const double& val, const int16_t& numAfterDecimal = 6,
                                  const int16_t& minStringWidth = 1);

    /** @brief Append a signed 32-bit integer field.
     *  @param val Integer to format.
     *  @param radix Base from 2 through 36. Negative non-decimal values use their unsigned bit pattern.
     *  @return True if the formatted field was appended.
     */
    bool addIntStrMessageField(const int32_t& val, const int16_t& radix = 10);

    /** @brief Append an unsigned 32-bit integer field.
     *  @param val Integer to format.
     *  @param radix Base from 2 through 36.
     *  @return True if the formatted field was appended.
     */
    bool addUIntStrMessageField(const uint32_t& val, const int16_t& radix = 10);

    /** @brief Append a comma.
     *  @return True on success.
     */
    bool addDelimiter();

    /** @brief Append a newline.
     *  @return True on success.
     */
    bool addNewline();

    /** @brief Append the checksum of the bytes already in the draft.
     *  @return True on success. Select text or binary with setLogType().
     */
    bool addChecksumMessageField();

    /** @brief Append an escaped CSV text field, adding quotes as needed.
     *  @param text Null-terminated text. Commas, quotes, CR and LF trigger quoting.
     *  @return True on success.
     */
    bool addCsvText(const char* text);

    /** @brief Commit a complete draft without performing sink I/O.
     *  @return True if the record was queued. Read lastStatus() on failure.
     *  @details A queued record may occupy both buffers. A failed field poisons
     *           its draft until resetMessageIndex() is called.
     */
    bool commitMessage();

    /** @brief Commit a draft and try to drain a full block if the record spans buffers.
     *  @return Legacy result. True if the operation attempted a drain, even if it failed.
     *          Read lastStatus() for the outcome.
     */
    bool finishUpMessage();

    /** @brief Append the entire native representation of a value.
     *  @tparam T Type of the value. Use trivially copyable values for binary formats.
     *  @param val Object to read.
     *  @return True if the complete representation was appended.
     */
    template <typename T>
    bool addMessageField(const T& val)
    {
        return addBytes(&val, sizeof(T));
    }

    /** @brief Append bytes from an object's native representation.
     *  @tparam T Type of the value. Use trivially copyable values for binary formats.
     *  @param val Object to read.
     *  @param len Bytes to copy. Must not exceed sizeof(T).
     *  @return True if all requested bytes were appended.
     */
    template <typename T>
    bool addMessageField(const T& val, const uint16_t& len)
    {
        if (len > sizeof(T))
            return rejectField(log_space::Status::InvalidArgument);
        return addBytes(&val, len);
    }

    /** @brief Append bytes from a contiguous range.
     *  @param data Source data. Null is allowed only for a zero length.
     *  @param len Number of source bytes available to copy.
     *  @return True if all bytes were appended.
     */
    bool addBytes(const void* data, size_t len);

    /** @brief Append bytes from a mutable byte pointer.
     *  @param val Source buffer.
     *  @param len Number of bytes to copy.
     *  @return True if all bytes were appended.
     */
    bool addMessageFieldPtr(uint8_t* val, const uint16_t& len);

    /** @brief Append a known number of bytes from a text buffer without escaping.
     *  @param val Source buffer.
     *  @param len Number of bytes to copy.
     *  @return True if all bytes were appended.
     */
    bool addMessageFieldPtr(const char* val, const uint16_t& len);

protected:
    /** @brief Bytes accepted by one sink write and its outcome. */
    struct WriteResult
    {
        size_t count; ///< Acknowledged prefix length.
        log_space::Status status; ///< Sink outcome.
    };

    /** @brief Drain committed bytes through a sink callable.
     *  @tparam Writer Callable accepting a byte pointer and a size and returning WriteResult.
     *  @param write Writer to invoke in order.
     *  @param all True to write partial blocks as well as full blocks.
     *  @return Number of bytes acknowledged before stopping.
     */
    template<typename Writer>
    int drain(Writer write, bool all)
    {
        using log_space::Status;
        if (!_isConnected)
        {
            status = Status::NotConnected;
            return 0;
        }

        stageTail();
        int total = 0;
        status = Status::Ok;
        while (buffIndex != 0 && (all || buffIndex == sizeof(buff)))
        {
            const size_t requested = buffIndex;
            const WriteResult result = write(buff, requested);
            if (result.count > requested)
            {
                status = Status::WriteFailed;
                break;
            }

            if (result.count != 0)
            {
                buffIndex -= result.count;
                total += static_cast<int>(result.count);
                if (buffIndex != 0)
                    consumePrefix(result.count);
            }

            if (result.status != Status::Ok || result.count < requested)
            {
                status = result.status != Status::Ok ? result.status :
                         (result.count == 0 ? Status::WriteFailed : Status::ShortWrite);
                break;
            }

            stageTail();
        }
        return total;
    }

    /** @brief Default automatic drain for sinks that do not provide a block-only implementation.
     *  @return Bytes accepted by the sink.
     */
    virtual int flushForSpace() { return flush(); }

    bool _isConnected = false; ///< Sink attachment state.
    bool csv = true;            ///< Format selector.
    char buff[log_space::BUFF_SIZE] = {}; ///< Committed data waiting for the sink.
    uint32_t buffIndex = 0;              ///< Bytes occupied in buff.
    char message[log_space::MAX_MESSAGE_LEN] = {}; ///< Draft or committed tail.
    uint32_t messageIndex = 0;           ///< Bytes occupied in message.
    char field[log_space::MAX_FIELD_LEN] = {}; ///< Temporary formatter storage.
    log_space::Status status = log_space::Status::Ok; ///< Most recent operation status.

private:
    bool rejectField(log_space::Status reason);
    bool editable();
    bool formatUInt(uint32_t value, int radix, bool negative);
    void stageTail();
    void consumePrefix(size_t count);
    size_t stageBytes(size_t offset);

    size_t tailOffset = 0;
    bool tailCommitted = false;
    log_space::Status fieldError = log_space::Status::Ok;
};
