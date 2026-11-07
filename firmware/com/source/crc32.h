#ifndef __CRC32_H
#define __CRC32_H

#include "common.h"

// Начальное значение контрольной суммы
constexpr auto CRC32_INIT = UINT32_MAX;

// Производит расчет контрольной суммы
uint32_t crc32(const void *source, size_t size, uint32_t crc);

#endif // __CRC32_H
