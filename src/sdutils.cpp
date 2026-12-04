#include "sdutils.h"
#include "Utils.h"

#include <stdio.h>
#include <string.h>

namespace
{
void clearOutput(char* out, size_t capacity)
{
    if (out && capacity != 0)
        out[0] = '\0';
}

void copyComponent(const char* source, size_t length, char* out, size_t capacity)
{
    const size_t count = length < capacity - 1 ? length : capacity - 1;
    memmove(out, source, count);
    out[count] = '\0';
}

size_t trimmedLength(const char* path)
{
    size_t length = strlen(path);
    while (length != 0 && path[length - 1] == '/')
        --length;
    return length;
}
}

bool joinPath(const char* path, const char* add, char* out, size_t outSize)
{
    if (!path || !add || !out || outSize == 0)
    {
        clearOutput(out, outSize);
        return false;
    }

    const size_t pathLength = strlen(path);
    const bool aliasAdd = out == add;
    if (pathLength != 0)
        while (*add == '/')
            ++add;

    const size_t addLength = strlen(add);
    const bool separator = pathLength != 0 && addLength != 0 && path[pathLength - 1] != '/';
    const size_t capacity = outSize - 1;
    const size_t prefix = pathLength < capacity ? pathLength : capacity;
    const size_t suffixStart = prefix + (separator && prefix < capacity ? 1u : 0u);
    const size_t available = capacity - suffixStart;
    const size_t suffix = addLength < available ? addLength : available;
    if (aliasAdd)
        memmove(out + suffixStart, add, suffix);
    memmove(out, path, prefix);
    if (!aliasAdd)
        memmove(out + suffixStart, add, suffix);
    if (suffixStart > prefix)
        out[prefix] = '/';
    out[suffixStart + suffix] = '\0';

    return prefix == pathLength && suffix == addLength && (!separator || suffixStart > prefix);
}

void join(const char* path, const char* add, char* out, size_t outSize)
{
    joinPath(path, add, out, outSize);
}

void basename(const char* path, char* out, size_t outSize)
{
    if (!path || !out || outSize == 0)
    {
        clearOutput(out, outSize);
        return;
    }
    const size_t length = trimmedLength(path);
    size_t start = length;
    while (start != 0 && path[start - 1] != '/')
        --start;
    copyComponent(path + start, length - start, out, outSize);
}

void dirname(const char* path, char* out, size_t outSize)
{
    if (!path || !out || outSize == 0)
    {
        clearOutput(out, outSize);
        return;
    }
    size_t separator = trimmedLength(path);
    if (separator == 0)
    {
        copyComponent(*path == '/' ? "/" : ".", 1, out, outSize);
        return;
    }
    while (separator != 0 && path[separator - 1] != '/')
        --separator;
    if (separator == 0)
    {
        copyComponent(".", 1, out, outSize);
        return;
    }
    while (separator > 1 && path[separator - 1] == '/')
        --separator;
    copyComponent(path, separator, out, outSize);
}

bool mkdir(SdFs& sd, const char* path)
{
    if (!path || *path == '\0')
        return false;

    FsFile file;
    // A mounted volume always has a working directory, including at the root.
    if (strcmp(path, ".") == 0)
        return sd.fatType() != 0;
    const bool opened = file.open(&sd, path, O_RDONLY);
    if (opened)
    {
        const bool isDirectory = file.isDir();
        const bool closed = file.close();
        return isDirectory && closed;
    }
    return sd.mkdir(path, true);
}

bool findUniqueFileName(SdFs& sd, const char* path, char* out, size_t outSize)
{
    if (!path || !out || outSize == 0 || sd.fatType() == 0)
    {
        clearOutput(out, outSize);
        return false;
    }

    char original[log_space::MAX_FILE_PATH_LEN + 1];
    size_t length = 0;
    while (length < sizeof(original) && path[length] != '\0')
        ++length;
    if (length == 0 || length == sizeof(original) || path[length - 1] == '/' || length >= outSize)
    {
        clearOutput(out, outSize);
        return false;
    }
    memcpy(original, path, length + 1);

    const char* leaf = strrchr(original, '/');
    leaf = leaf ? leaf + 1 : original;
    if (strcmp(leaf, ".") == 0 || strcmp(leaf, "..") == 0)
    {
        clearOutput(out, outSize);
        return false;
    }
    const char* dot = strrchr(leaf, '.');
    if (!dot || dot == leaf)
        dot = original + length;

    memcpy(out, original, length + 1);
    if (!sd.exists(out))
        return true;

    const int stem = static_cast<int>(dot - original);
    // Honor both the caller's destination and the library's maximum usable file path.
    const size_t capacity = outSize < sizeof(original) ? outSize : sizeof(original);
    for (unsigned int suffix = 1; suffix <= 9999; ++suffix)
    {
        const int required = snprintf(out, capacity, "%.*s(%u)%s", stem, original, suffix, dot);
        if (required < 0 || static_cast<size_t>(required) >= capacity)
            break;
        if (!sd.exists(out))
            return true;
    }

    clearOutput(out, outSize);
    return false;
}

void uniqueFileName(SdFs& sd, FsFile&, const char* path, char* out, size_t outSize)
{
    findUniqueFileName(sd, path, out, outSize);
}
