#include "crc32.h"

RAM_GCC
uint32_t crc32(const void *source, size_t size, uint32_t crc)
{
    assert(source != NULL);

    const auto data = (const uint8_t *)source;
    for (size_t i = 0; i < size; i++)
    {
        crc ^= data[i];
        for (auto j = 0; j < 8; j++)
            crc = (crc >> 1) ^ (0xEDB88320 & (uint32_t)(-(int32_t)(crc & 1)));
    }
    return crc;
}
