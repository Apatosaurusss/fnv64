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
    if (!path || *path == '\0')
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

namespace
{
// Faithful port of fnv_00aa2ac0::RemoveParentDirSegments (0x00aa2ac0). The reference shifts the tail after each "\.."
// with pointer offsets rather than an index, so the loop below keeps its shape: a reader can compare it with the
// listing line by line.
void remove_parent_dir_segments(char* path)
{
    path_standardize(path);
    path_remove_dot_slash(path);

    char* current = path;
    if (path_is_relative(path))
    {
        while (*current == '.' || *current == kSeparator)
            ++current;
    }
    else
    {
        current = path_skip_prefix(path);
    }

    if (*current == '\0')
        return;

    char* end = current + std::strlen(current) + 1;
    char* found = std::strstr(current, "\\..");
    while (found)
    {
        *found = '\0';
        char* destination = std::strrchr(current, kSeparator);
        if (destination)
        {
            found += 3;
        }
        else
        {
            found += 4;
            destination = current;
        }

        std::ptrdiff_t remaining = end - found;
        if (remaining > 0)
        {
            const std::ptrdiff_t shift = found - destination;
            do
            {
                *destination = destination[shift];
                ++destination;
                --remaining;
            } while (remaining);
        }
        found = std::strstr(current, "\\..");
    }
}
} // namespace

std::size_t path_build_absolute(char* out, std::size_t outSize, const char* relative, const char* base)
{
    if (!out || outSize == 0)
        return 0;
    if (!relative || !base || *base == '\0')
    {
        out[0] = '\0';
        return 0;
    }

    const std::size_t baseLength = std::strlen(base);
    const std::size_t relativeLength = std::strlen(relative);
    const bool appendSeparator = base[baseLength - 1] != kSeparator;
    const std::size_t total = baseLength + (appendSeparator ? 1 : 0) + relativeLength + 1;
    if (outSize < total)
    {
        out[0] = '\0';
        return 0;
    }

    std::memcpy(out, base, baseLength);
    std::size_t at = baseLength;
    if (appendSeparator)
        out[at++] = kSeparator;
    std::memcpy(out + at, relative, relativeLength);
    at += relativeLength;
    out[at] = '\0';

    remove_parent_dir_segments(out);
    return std::strlen(out);
}