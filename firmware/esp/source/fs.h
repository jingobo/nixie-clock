#ifndef __FS_H
#define __FS_H

#include "os.h"

// Инициализация модуля
void fs_init(void);
// Монтирование тома
bool fs_mount(void);
// Размонтирование тома
void fs_unmount(void);

// Открытие файла
os_file_t fs_open(const char *path);
// Получает раздел файловой системы
const esp_part_t * fs_part_get(void);

#endif // __FS_H
