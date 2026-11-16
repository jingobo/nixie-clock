#include "os.h"
#include "dfu.h"
#include "log.h"
#include "core.h"
#include <proto/dfu.inc.h>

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
    // Текущий этап
    dfu_stage_t stage = DFU_STAGE_IDLE;
} dfu_state;

// Файловая система образа
static os_fs_t dfu_fs;

// Обработчик команды запроса состояния обновления
static class dfu_command_handler_state_get_t : public ipc_responder_template_t<dfu_command_state_get_t>
{
protected:
    // Обработка данных
    virtual void work(bool idle) override final
    {
        if (idle)
            return;

        // Прогресс
        uint8_t progress;
        // Текущее состояние
        const dfu_stage_t stage = dfu_state.stage;
        switch (stage)
        {
            case DFU_STAGE_UPLOAD:
                {
                    const uint32_t size = dfu_state.size;
                    const uint32_t written = dfu_state.written;
                    progress = size > 0 ?
                        minimum<uint8_t>(written * 100 / size, 100) :
                        0;
                }
                break;

            case DFU_STAGE_DONE:
                progress = 100;
                break;

            default:
                progress = 0;
                break;
        }

        // Отправляем ответ
        command.response.stage = stage;
        command.response.progress = progress;
        transmit();
    }
} dfu_command_handler_state_get;

void dfu_init(void)
{
    dfu_fs.init(0x01);
    core_handler_add(dfu_command_handler_state_get);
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
    dfu_state.stage = DFU_STAGE_UPLOAD;
    LOGI("Start with size %u", size);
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
    dfu_state.stage = DFU_STAGE_VERIFY;

    LOGI("Image validation...");

    // Монтирование (проверка контрольной суммы)
    if (!dfu_fs.mount())
    {
        LOGE("Mount failed!");
        dfu_state.stage = DFU_STAGE_ERROR;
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
            dfu_state.stage = DFU_STAGE_ERROR;
            return false;
        }

    LOGI("Image valid");
    dfu_state.stage = DFU_STAGE_DONE;
    return true;
}

void dfu_abort(dfu_token_t token)
{
    // Проверка токена
    if (dfu_state.token != token)
        return;

    dfu_state.token = NULL;
    dfu_state.stage = DFU_STAGE_IDLE;
    LOGW("Aborted at %u of %u", dfu_state.written, dfu_state.size);
}
