#ifndef __FS_H
#define __FS_H

#include "os.h"

// Инициализация модуля
void fs_init(void);
// Открытие файла
os_file_t fs_open(const char *path);

#endif // __FS_H
