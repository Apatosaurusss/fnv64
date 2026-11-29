#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>

using FileOffset = std::uint64_t;

class ReadOnlyFile
{
public:
    explicit ReadOnlyFile(const std::filesystem::path& path)
        : stream_(path, std::ios::binary | std::ios::ate)
    {
        static_assert(std::numeric_limits<std::streamoff>::digits >= 63);
        const std::streamoff end = stream_.tellg();
        if (end >= 0 && stream_.seekg(0, std::ios::beg))
        {
            size_ = static_cast<FileOffset>(end);
            ready_ = true;
        }
    }

    explicit operator bool() const { return ready_ && static_cast<bool>(stream_); }
    FileOffset size() const { return size_; }
    FileOffset position() const { return position_; }

    bool seek(FileOffset offset)
    {
        if (!*this || offset > size_ ||
            !stream_.seekg(static_cast<std::streamoff>(offset), std::ios::beg))
            return false;
        position_ = offset;
        return true;
    }

    bool read_exact(void* buffer, std::size_t count)
    {
        if (!*this || (count != 0 && buffer == nullptr) || count > size_ - position_ ||
            count > static_cast<std::uint64_t>(std::numeric_limits<std::streamsize>::max()))
            return false;
        if (count == 0)
            return true;
        if (!stream_.read(static_cast<char*>(buffer), static_cast<std::streamsize>(count)))
            return false;
        position_ += count;
        return true;
    }

private:
    std::ifstream stream_;
    FileOffset size_ = 0;
    FileOffset position_ = 0;
    bool ready_ = false;
};
