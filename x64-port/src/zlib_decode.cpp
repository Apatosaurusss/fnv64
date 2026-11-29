#include "zlib_decode.hpp"
#include "virtual_pages.hpp"

#include <cstring>
#include <limits>

namespace
{
voidpf allocate_inflate(voidpf context, uInt count, uInt width) noexcept
{
    if (count == 0 || width == 0 || count > std::numeric_limits<std::size_t>::max() / width)
        return nullptr;
    const auto bytes = static_cast<std::size_t>(count) * width;
    auto* buffer = static_cast<PageScratch*>(context)->allocate(bytes, alignof(std::max_align_t));
    if (buffer)
        std::memset(buffer, 0, bytes);
    return buffer;
}

void free_inflate(voidpf context, voidpf memory) noexcept
{
    static_cast<PageScratch*>(context)->deallocate(memory);
}
}

bool decode_zlib(const Bytef* source, uInt sourceSize, Bytef* target,
                 uInt targetCapacity, uLong expectedSize)
{
    auto& scratch = thread_scrap_heap();
    // The patched inflater reads the incoming state pointer.
    z_stream stream{};
    stream.zalloc = allocate_inflate;
    stream.zfree = free_inflate;
    stream.opaque = &scratch;
    stream.next_in = const_cast<Bytef*>(source);
    stream.avail_in = sourceSize;
    stream.next_out = target;
    stream.avail_out = targetCapacity;
    if (inflateInit(&stream) != Z_OK)
        return false;

    const auto status = inflate(&stream, Z_FINISH);
    const bool decoded = status == Z_STREAM_END && stream.total_out == expectedSize;
    const auto endStatus = inflateEnd(&stream);
    return decoded && endStatus == Z_OK;
}
