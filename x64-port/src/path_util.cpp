#include "path_util.hpp"

#include <cctype>
#include <cstring>

namespace
{
constexpr char kSeparator = '\\';
} // namespace

bool path_standardize(char* path)
{
    if (!path)
        return false;

    bool changed = false;
    const std::size_t length = std::strlen(path);
    bool previous_was_separator = false;
    std::size_t out = 0;
    for (std::size_t i = 0; i < length; ++i)
    {
        char c = path[i];
        if (c == '/')
        {
            changed = true;
            c = kSeparator;
        }
        const bool is_separator = c == kSeparator;
        if (is_separator && previous_was_separator && i > 1)
        {
            // A second separator is dropped; the first two are kept for a UNC prefix.
            changed = true;
            continue;
        }
        path[out++] = c;
        previous_was_separator = is_separator;
    }
    path[out] = '\0';
    return changed;
}

void path_remove_dot_slash(char* path)
{
    if (!path)
        return;
    constexpr char kPattern[] = "\\.\\";
    char* at = std::strstr(path, kPattern);
    while (at)
    {
        char* after = at + 2;   // past "\." and onto the second separator
        const std::size_t tail = std::strlen(after);
        std::memmove(at, after, tail + 1);
        at = std::strstr(path, kPattern);
    }
}

bool path_is_relative(const char* path)
{
    if (!path)
        return true;
    const std::size_t length = std::strlen(path);
    if (length < 2)
        return true;

    const char first = path[0];
    if (first == '\\' || first == '/')
        return false;

    const auto lower = static_cast<char>(std::tolower(static_cast<unsigned char>(first)));
    if (path[1] != ':')
        return true;
    return static_cast<unsigned char>(lower - 'a') > 25;
}

char* path_skip_prefix(char* path)
{
    if (!path)
        return path;

    if (path[0] == kSeparator && path[1] == kSeparator)
    {
        char* separator = std::strchr(path + 2, kSeparator);
        return separator ? separator + 1 : path + std::strlen(path);
    }

    if (path[0] == kSeparator)
        return path + 1;

    const auto lower = static_cast<char>(std::tolower(static_cast<unsigned char>(path[0])));
    if (path[1] != ':' || static_cast<unsigned char>(lower - 'a') > 25)
        return path;

    path += 2;
    if (*path != kSeparator)
        return path;
    return path + 1;
}
