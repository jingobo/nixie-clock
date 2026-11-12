#include "os.h"
#include "dfu.h"
#include "log.h"

// Имя модуля для логирования
LOG_TAG_DECL("DFU");

// Состояние загрузки
static struct
{
    // Объявленный размер образа
    uint32_t size;
    // Количество записанных байт
    uint32_t written;
    // Граница стертой области
    uint32_t erased;
    // Текущий токен
    dfu_token_t token = NULL;
} dfu_state;

// Файловая система образа
static os_fs_t dfu_fs;

void dfu_init(void)
{
    dfu_fs.init(0x01);
}

dfu_result_t dfu_begin(dfu_token_t token, uint32_t size)
{
    if (!dfu_fs.ready())
        return DFU_RESULT_FLASH;
    if (dfu_state.token != NULL)
        return DFU_RESULT_BUSY;
    if (size <= 0)
        return DFU_RESULT_INVALID;
    if (size > dfu_fs.part->size)
        return DFU_RESULT_TOO_BIG;

    dfu_state.token = token;
    dfu_state.size = size;
    dfu_state.written = 0;
    dfu_state.erased = 0;
    LOGI("Begin, size %u", size);
    return DFU_RESULT_OK;
}

bool dfu_write(dfu_token_t token, const void *data, uint32_t size)
{
    // Проверка аргументов и состояния
    assert(data != NULL);

    // Проверка токена
    if (dfu_state.token != token)
        return false;

    // Не более объявленного размера
    if (size > dfu_state.size - dfu_state.written)
        return false;

    // Стирание секторов непосредственно перед записью
    const auto offset = dfu_state.written + size;
    while (dfu_state.erased < offset)
    {
        if (esp_partition_erase_range(dfu_fs.part, dfu_state.erased, SPI_FLASH_SEC_SIZE) != ESP_OK)
        {
            LOGE("Erase failed at 0x%08x!", dfu_state.erased);
            return false;
        }
        dfu_state.erased += SPI_FLASH_SEC_SIZE;
    }

    // Запись
    if (esp_partition_write(dfu_fs.part, dfu_state.written, data, size) != ESP_OK)
    {
        LOGE("Write failed at 0x%08x!", dfu_state.written);
        return false;
    }
    dfu_state.written = offset;
    return true;
}

bool dfu_end(dfu_token_t token)
{
    // Проверка токена
    if (dfu_state.token != token)
        return false;

    // Проверка состояния
    assert(dfu_state.written == dfu_state.size);
    dfu_state.token = NULL;

    // Монтирование (проверка контрольной суммы)
    if (!dfu_fs.mount())
    {
        LOGE("Mount failed!");
        return false;
    }

    // Обязательные файлы образа
    static const char * const DFU_FILES[] =
    {
        "/esp.bin",
        "/stm.bin",
        "/web.rom"
    };

    // Проверка наличия обязательных файлов
    for (auto name : DFU_FILES)
        if (!dfu_fs.open(name).opened())
        {
            LOGE("File %s not found!", name);
            return false;
        }

    LOGI("Image valid");
    return true;
}

void dfu_abort(dfu_token_t token)
{
    // Проверка токена
    if (dfu_state.token != token)
        return;

    dfu_state.token = NULL;
    LOGW("Aborted at %u of %u", (unsigned)dfu_state.written, (unsigned)dfu_state.size);
}
