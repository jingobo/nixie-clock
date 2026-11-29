#ifndef __FLASH_H
#define __FLASH_H

#include "typedefs.h"

// Размер страницы Flash [байт]
constexpr uint32_t FLASH_PAGE_SIZE = 1024;
// Размер страницы Flash [слов]
constexpr uint32_t FLASH_PAGE_WSIZE = FLASH_PAGE_SIZE / sizeof(uint16_t);

// Производит чистку страницы
RAM_IAR
void flash_page_erase(const void *address);
// Производит запись страницы
RAM_IAR
void flash_page_write(const void *address, const void *source, uint32_t wsize);

#endif // __FLASH_H
