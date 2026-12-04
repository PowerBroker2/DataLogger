#pragma once

/** @file SdLogger.h
 *  @brief DataLogger sink for FAT and exFAT cards using SdFat 2.
 */

#include <SdFat.h>
#include "Base.h"
#include "sdutils.h"

/** @brief Ordered buffered logger for an SDIO or SPI SD card. */
class SdLogger : public LoggerBase
{
public:
    /** @brief Construct a disconnected SD logger. Append mode is enabled by default. */
    SdLogger() = default;
    /** @brief Make a best-effort drain, sync, and close. Use endChecked() to handle failures. */
    ~SdLogger() override;

    SdLogger(const SdLogger&) = delete;
    SdLogger& operator=(const SdLogger&) = delete;

    /** @brief Start logging using the legacy SDIO setup API.
     *  @param config SDIO configuration.
     *  @param path Relative or absolute file path on the card.
     */
    void begin(const SdioConfig& config, const char* path);

    /** @brief Mount the card through SDIO and open a log file.
     *  @param config SDIO configuration.
     *  @param path Relative or absolute file path on the card.
     *  @return True if mounted and opened. Read lastStatus() on failure.
     */
    bool beginChecked(const SdioConfig& config, const char* path);

    /** @brief Mount the card through SPI and open a log file.
     *  @param config SPI configuration.
     *  @param path Relative or absolute file path on the card.
     *  @return True if mounted and opened. Read lastStatus() on failure.
     */
    bool beginChecked(const SdSpiConfig& config, const char* path);

    /** @brief Attempt to drain, sync, and close. Check lastStatus() or use endChecked(). */
    void end() override;

    /** @brief Drain, sync, and close the file.
     *  @return True if finished. A drain or sync error leaves the file open for retry.
     */
    bool endChecked();

    /** @brief Open a path using the legacy file-path setter.
     *  @param path Target path on the mounted card.
     */
    void setLogFilePath(const char* path);

    /** @brief Drain the current file and open a path on the mounted card.
     *  @param path Target path. Missing parent directories are created.
     *  @return True on success. Path and directory validation precede closing the current file.
     */
    bool openLogFile(const char* path);

    /** @brief Get the last successfully opened log file path.
     *  @return Internal null-terminated path buffer. Do not modify its contents.
     */
    char* getLogFilePath();

    /** @brief Choose how the next file open handles an existing file.
     *  @param enabled True to append. False to truncate on open.
     */
    void setAppend(bool enabled);

    /** @brief Drain the buffer and attempt to sync the file.
     *  @return Number of bytes accepted by SdFat before stopping. Read lastStatus() for durability.
     */
    int flush() override;

    /** @brief Write all committed bytes to SdFat, leaving filesystem sync to the caller.
     *  @return Number of bytes accepted before stopping. Read lastStatus() for write errors.
     */
    int writePending();

    /** @brief Drain all buffered data and sync the filesystem.
     *  @return True only when writing and syncing both succeed.
     */
    bool sync();

protected:
    /** @brief Write full blocks without a filesystem sync.
     *  @return Bytes accepted by SdFat.
     */
    int flushForSpace() override;

    SdFs sd;      ///< Mounted filesystem.
    FsFile logFile; ///< Active file handle.
    bool append = true; ///< Next open uses append semantics when true.
    char filePath[log_space::MAX_FILE_PATH_LEN + 1] = {}; ///< Last opened SD file path.
    char dirPath[log_space::MAX_FILE_PATH_LEN + 1] = {}; ///< Parent directory of the last opened path.

private:
    template<typename Config>
    bool mountAndOpen(const Config& config, const char* path);

    WriteResult writeFile(const char* data, size_t count);
    bool sdReady = false;
};
