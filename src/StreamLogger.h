#pragma once

/** @file StreamLogger.h
 *  @brief DataLogger sink for an Arduino Stream.
 */

#include "Base.h"

/** @brief Ordered buffered logger for any Arduino Stream. */
class StreamLogger : public LoggerBase
{
public:
    /** @brief Construct a disconnected Stream logger. */
    StreamLogger() = default;
    /** @brief Make a best-effort drain. The attached Stream must still exist. */
    ~StreamLogger() override;

    StreamLogger(const StreamLogger&) = delete;
    StreamLogger& operator=(const StreamLogger&) = delete;

    /** @brief Attach a Stream using the legacy setup API.
     *  @param target Stream that must outlive this logging session.
     */
    void begin(Stream& target);

    /** @brief Attach a Stream after draining any previous session.
     *  @param target Stream that must outlive this logging session.
     *  @return True if attached. A failed drain preserves the old session for retry.
     */
    bool beginChecked(Stream& target);

    /** @brief Attempt to drain and detach. Check lastStatus() or use endChecked(). */
    void end() override;

    /** @brief Drain all committed bytes before detaching.
     *  @return True when finished. A short write leaves the session attached and preserves the remainder.
     */
    bool endChecked();

    /** @brief Write committed bytes to the attached Stream.
     *  @return Number of bytes accepted. A short write leaves the remaining bytes queued.
     */
    int flush() override;

protected:
    /** @brief Drain a full block during legacy record completion.
     *  @return Number of bytes accepted by the Stream.
     */
    int flushForSpace() override;

    Stream* stream = nullptr; ///< Non-owning pointer to the active Stream.

private:
    int drainStream(bool all);
};
