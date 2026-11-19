#include "fs.h"
#include "log.h"

// Имя модуля для логирования
LOG_TAG_DECL("FS");

// Файловая система
static os_fs_t fs;

void fs_init(void)
{
    fs.init(0x00);
    fs_mount();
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

const esp_part_t * fs_part_get(void)
{
    return fs.part;
}

void fs_unmount(void)
{
    fs.unmount();
    LOGI("Unmounted");
}

bool fs_mount(void)
{
    if (fs.mount())
    {
        LOGI("Mounted");
        return true;
    }
    LOGE("Mount failed!");
    return false;
}
