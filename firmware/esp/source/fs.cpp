#include "fs.h"
#include "os.h"
#include "log.h"

// Имя модуля для логирования
LOG_TAG_DECL("FS");

// Файловая система
static os_fs_t fs;

void fs_init(void)
{
    fs.init(0x00);
    if (fs.mount())
        LOGI("Mounted");
    else
        LOGE("Mount failed!");
}

os_file_t fs_open(const char *path)
{
    // Проверка аргументов
    assert(path != NULL);
    // Пробуем открыть
    auto result = fs.open(path);
    // Лог
    if (!result.opened())
        LOGW("Open file \"%s\" failed!", path);
    // Результат
    return result;
}
