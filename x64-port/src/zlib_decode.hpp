#pragma once

#include <zlib.h>

bool decode_zlib(const Bytef* source, uInt sourceSize, Bytef* target,
                 uInt targetCapacity, uLong expectedSize);
