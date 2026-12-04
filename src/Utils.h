#pragma once

/** @file Utils.h
 *  @brief DataLogger format constants and operation status.
 */

#include <Arduino.h>

/** @brief Format selectors, wire constants, and buffer capacities. */
namespace log_space
{
    constexpr bool CSV = true;      ///< Format numeric checksums as decimal text.
    constexpr bool BINARY = false;  ///< Append binary checksums in native byte order.
    constexpr char ver[] = "0.0.1";  ///< Legacy record-format version.
    constexpr uint16_t PREAMBLE = 0x0A0D; ///< Legacy binary preamble value.
    constexpr float INVALID_NUM = -999999.0f; ///< Optional numeric missing-value marker.
    constexpr char INVALID_STR[] = "-"; ///< Optional text missing-value marker.
    constexpr int MAX_MESSAGE_LEN = 500;   ///< Maximum bytes per record, including framing.
    constexpr int MAX_FIELD_LEN = 100;     ///< Temporary formatting capacity including the terminator.
    constexpr int BUFF_SIZE = 512;        ///< Output block size in bytes.
    constexpr int MAX_FILE_PATH_LEN = 100; ///< Maximum SD logger path length, excluding the terminator.

    /** @brief Outcome of a checked logger operation. */
    enum class Status : uint8_t
    {
        Ok,             ///< Operation succeeded.
        NotConnected,   ///< No destination is open.
        InvalidArgument,///< Invalid pointer, size, radix, format parameter, or path.
        FieldTooLong,   ///< The formatted value cannot fit in the field buffer.
        RecordTooLong,  ///< The resulting record would exceed MAX_MESSAGE_LEN.
        EmptyRecord,    ///< There is no record to commit.
        WouldBlock,     ///< A committed record occupies the draft buffer. Drain it and retry.
        ShortWrite,     ///< The destination accepted only part of the request.
        WriteFailed,    ///< The destination failed or reported no progress.
        SyncFailed,     ///< The SD filesystem could not sync the file.
        MountFailed,    ///< The SD filesystem could not be initialized.
        OpenFailed,     ///< The directory or log file could not be opened.
        CloseFailed     ///< The log file could not be closed cleanly.
    };
}
