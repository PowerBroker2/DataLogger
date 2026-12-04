#pragma once

/** @file sdutils.h
 *  @brief Bounded SD path and filename helpers.
 */

#include <Arduino.h>
#include <SdFat.h>

/** @brief Join two path components.
 *  @param path Base path.
 *  @param add Component to append.
 *  @param out Destination. It may equal either input if the other input is independent.
 *  @param outSize Destination capacity including the terminator.
 *  @return True if the complete path fits. A shorter destination receives a terminated prefix.
 */
bool joinPath(const char* path, const char* add, char* out, size_t outSize);

/** @brief Join two components using the legacy interface.
 *  @param path Base path.
 *  @param add Component to append.
 *  @param out Destination buffer.
 *  @param outSize Destination capacity including the terminator.
 */
void join(const char* path, const char* add, char* out, size_t outSize);

/** @brief Extract the last component after removing trailing separators.
 *  @param path Source path. A path consisting entirely of separators has an empty basename.
 *  @param out Destination. It may overlap path.
 *  @param outSize Destination capacity including the terminator.
 */
void basename(const char* path, char* out, size_t outSize);

/** @brief Extract the parent directory, or "." for a relative leaf.
 *  @param path Source path.
 *  @param out Destination. It may overlap path.
 *  @param outSize Destination capacity including the terminator.
 */
void dirname(const char* path, char* out, size_t outSize);

/** @brief Ensure that a directory exists, including missing parents.
 *  @param sd Mounted filesystem.
 *  @param path Directory path.
 *  @return True if the path is a directory or was successfully created.
 */
bool mkdir(SdFs& sd, const char* path);

/** @brief Find an unused path, adding "(N)" before the last extension as needed.
 *  @param sd Mounted filesystem.
 *  @param path Desired path. A leading dot in a filename is part of the stem.
 *  @param out Destination. It may equal path.
 *  @param outSize Destination capacity including the terminator.
 *  @return True if a candidate fits and is unused. Failure clears a writable destination.
 *  @details Checks the original name and up to 9999 numbered variants. It does not reserve the result.
 */
bool findUniqueFileName(SdFs& sd, const char* path, char* out, size_t outSize);

/** @brief Find an unused path using the legacy interface.
 *  @param sd Mounted filesystem.
 *  @param logFile Retained for compatibility. The file is not opened or changed.
 *  @param path Desired path.
 *  @param out Destination for the result, or an empty string on failure.
 *  @param outSize Destination capacity including the terminator.
 */
void uniqueFileName(SdFs& sd, FsFile& logFile, const char* path, char* out, size_t outSize);
