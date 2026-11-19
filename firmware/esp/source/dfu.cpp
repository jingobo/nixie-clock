#include "os.h"
#include "dfu.h"
#include "log.h"
#include "core.h"
#include <proto/dfu.inc.h>

// Имя модуля для логирования
LOG_TAG_DECL("DFU");

// Класс задачи продолжения обновления после загрузки образа
static class dfu_task_t final : public os_task_base_t
{
protected:
    // Обработчик задачи
    virtual void execute(void) override;

public:
    // Запуск задачи
    bool launch(void);

    // Конструктор по умолчанию
    dfu_task_t(void) : os_task_base_t("dfu")
    { }
} dfu_task;

// Текущее состояние обновления
static dfu_state_t dfu_state;

// Обработчик команды запроса состояния обновления
static class dfu_command_handler_state_get_t : public ipc_responder_template_t<dfu_command_state_get_t>
{
protected:
    // Обработка данных
    virtual void work(bool idle) override final
    {
        if (idle)
            return;

        // Отправляем ответ
        dfu_task.mutex.enter();
            command.response = dfu_state;
        dfu_task.mutex.leave();
        transmit();
    }
} dfu_command_handler_state_get;

// Значения прогресса текущего этапа
static struct
{
    // Текущее значение
    uint32_t current;
    // Максимальное значение
    uint32_t maximum;

    // Производит сброс прогресса
    void reset(uint32_t max)
    {
        assert(max > 0);
        current = 0;
        maximum = max;
    }
} dfu_progress;

// Файловая система образа
static os_fs_t dfu_fs;
// Текущий токен управления
static dfu_token_t dfu_token;
// Количество стертых байт текущего этапа
static uint32_t dfu_erased_size;

// Пролизводит установку токена управления
static void dfu_token_set(dfu_token_t token = NULL)
{
    dfu_task.mutex.enter();
        dfu_token = token;
        dfu_state.active = token != NULL;
    dfu_task.mutex.leave();
}

// Производит сброс состояния в начальное
static void dfu_state_reset(dfu_token_t token = NULL)
{
    dfu_task.mutex.enter();
        dfu_token_set(token);
        for (auto i = 0; i < DFU_STAGE_COUNT; i++)
            dfu_state.step[i] = DFU_STEP_IDLE;
    dfu_task.mutex.leave();
}

// Обновляет шаг для указанного этапа
static void dfu_state_step(dfu_stage_t stage, uint8_t value)
{
    assert(value <= DFU_STEP_SUCCESS);

    dfu_task.mutex.enter();
        dfu_state.step[stage] = value;
    dfu_task.mutex.leave();
}

// Обновляет прогресс для указанного этапа
static void dfu_state_progress(dfu_stage_t stage)
{
    assert(dfu_progress.maximum > 0);

    // Пересчет процента
    auto precent = dfu_progress.current * DFU_STEP_READY;
    precent /= dfu_progress.maximum;

    // Установка шага
    dfu_state_step(stage, minimum<uint8_t>(precent, DFU_STEP_READY));
}

// Состояние ошибки для указанного этапа
static void dfu_state_error(dfu_stage_t stage)
{
    dfu_state_step(stage, DFU_STEP_FAILED);
    dfu_token_set();
}

// Состояние успеха для указанного этапа
static void dfu_state_succes(dfu_stage_t stage)
{
    dfu_state_step(stage, DFU_STEP_SUCCESS);
}

// Подготовка к процессу связанному со стиранием
static void dfu_erase_reset(uint32_t size)
{
    dfu_erased_size = 0;
    dfu_progress.reset(size);
}

bool dfu_task_t::launch(void)
{
    assert(dfu_fs.ready());

    // Попытка запуститься
    dfu_token_set(this);
    if (start(true) || running())
        return true;

    // Откат
    dfu_token_set();
    return false;
}

void dfu_task_t::execute(void)
{
    // Признак продолжения обновления
    const auto resume = dfu_state.step[DFU_STAGE_UPLOAD] != DFU_STEP_READY;

    LOGI("Image validation...");
    dfu_state_step(DFU_STAGE_UPLOAD, DFU_STEP_VERIFY);

    // Монтирование образа
    if (!dfu_fs.mount())
    {
        if (resume)
        {
            LOGE("Mount failed!");
            dfu_state_error(DFU_STAGE_UPLOAD);
            return;
        }

        // Нормальная ситуация при старте
        LOGI("No image detected");
        return;
    }

    // Обязательные файлы образа
    static const char * const FILES[] =
    {
        "/esp.bin",
        "/stm.bin",
        "/web.rom"
    };

    // Проверка наличия обязательных файлов
    for (auto name : FILES)
    {
        // Проверка на наличие
        const auto file = dfu_fs.open(name);
        if (!file.opened())
        {
            LOGE("File %s not found!", name);
            dfu_state_error(DFU_STAGE_UPLOAD);
            return;
        }

        // Проверка на размер
        if (file.size() <= 0)
        {
            LOGE("File %s is empty!", name);
            dfu_state_error(DFU_STAGE_UPLOAD);
            return;
        }
    }

    LOGI("Image valid");
    dfu_state_succes(DFU_STAGE_UPLOAD);
    // Далее: перенос ROMFS, ESP, STM и метка завершения (порча первого заголовка)
    dfu_token_set();
}

void dfu_init(void)
{
    // Сброс состояния
    dfu_state_reset();

    // Обработчики IPC
    core_handler_add(dfu_command_handler_state_get);

    // Подготовка файловой системы
    dfu_fs.init(0x01);
    if (!dfu_fs.ready())
    {
        LOGE("Image partition not found!");
        return;
    }

    // Запуск возможного возвращения обновления
    if (!dfu_task.launch())
        LOGE("Unable to start task for resume!");
}

dfu_ack_t dfu_upload(dfu_token_t token, uint32_t size)
{
    assert(token != NULL);

    // Проверка файловой системы
    if (!dfu_fs.ready())
        return DFU_ACK_FLASH;

    // Проверка активности процесса
    if (dfu_token != NULL)
        return DFU_ACK_BUSY;

    // Проверка размера образа
    if (size <= 0 || size > dfu_fs.part->size)
        return DFU_ACK_SIZE;

    // Сброс состояния
    dfu_state_reset(token);
    dfu_erase_reset(size);
    LOGI("Upload start with size %u", size);
    return DFU_ACK_OK;
}

bool dfu_upload_input(dfu_token_t token, const void *data, uint32_t size)
{
    // Проверка аргументов и состояния
    assert(data != NULL);

    // Проверка токена
    if (dfu_token != token)
        return false;

    // Текущий адрес записи
    const auto address = dfu_progress.current;

    // Не более объявленного размера
    if (size > dfu_progress.maximum - address)
        return false;
    const auto offset = address + size;

    // Стирание секторов непосредственно перед записью
    while (dfu_erased_size < offset)
    {
        if (esp_partition_erase_range(dfu_fs.part, dfu_erased_size, SPI_FLASH_SEC_SIZE) != ESP_OK)
        {
            LOGE("Erase failed at 0x%08x!", dfu_erased_size);
            return false;
        }
        dfu_erased_size += SPI_FLASH_SEC_SIZE;
    }

    // Запись
    if (esp_partition_write(dfu_fs.part, address, data, size) != ESP_OK)
    {
        LOGE("Write failed at 0x%08x!", address);
        return false;
    }

    dfu_progress.current = offset;
    dfu_state_progress(DFU_STAGE_UPLOAD);
    return true;
}

bool dfu_upload_fin(dfu_token_t token)
{
    // Проверка токена
    if (dfu_token != token)
        return false;

    // Проверка состояния
    LOGI("Upload complete");
    assert(dfu_progress.current == dfu_progress.maximum);

    // Продолжение обновления
    if (dfu_task.launch())
        return true;

    // Не удалось запустить задачу продолжения
    LOGE("Unable to start task for continue!");
    dfu_state_error(DFU_STAGE_UPLOAD);
    return false;
}

void dfu_upload_abort(dfu_token_t token)
{
    // Проверка токена
    if (dfu_token != token)
        return;

    dfu_state_reset();
    LOGW("Upload aborted at %u!", dfu_progress.current);
}
