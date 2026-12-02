#include "fs.h"
#include "dfu.h"
#include "log.h"
#include "core.h"
#include <esp_ota_ops.h>
#include <proto/dfu.inc.h>
#include <proto/boot.inc.h>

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

// Событие успешного выполнения команды
static os_event_auto_t dfu_command_done_ev;

// Базовый класс обработчика команды загрузчика
template <typename COMMAND>
class dfu_command_handler_boot_t : public ipc_requester_template_t<COMMAND>
{
    using base_t = ipc_requester_template_t<COMMAND>;
public:
    // Запуск выполнения с ожиданием
    void execute(void)
    {
        base_t::transmit();
        dfu_command_done_ev.wait();
    }
};

// Обработчик команды управления загрузчиком
static class dfu_command_handler_boot_control_t final : public dfu_command_handler_boot_t<boot_command_control_t>
{
protected:
    // Событие обработки данных
    virtual void work(bool idle) override
    {
        // При простое ничего
        if (idle)
            return;

        if (command.response.success)
            // Готово
            dfu_command_done_ev.set();
        else
            // Повтор
            dfu_command_handler_boot_t::transmit();
    }
} dfu_command_handler_boot_control;


// Обработчик команды передачи данных загрузчику
static class dfu_command_handler_boot_data_t final : public dfu_command_handler_boot_t<boot_command_data_t>
{
protected:
    // Событие обработки данных
    virtual void work(bool idle) override
    {
        // При простое ничего
        if (idle)
            return;

        // Готово
        dfu_command_done_ev.set();
    }
} dfu_command_handler_boot_data;

// Текущее состояние обновления
static dfu_state_t dfu_state;

// Обработчик команды запроса состояния обновления
static class dfu_command_handler_state_get_t final : public ipc_responder_template_t<dfu_command_state_get_t>
{
protected:
    // Обработка данных
    virtual void work(bool idle) override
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

// Завершение работы с образом
static void dfu_image_release(void)
{
    dfu_fs.unmount();
    if (esp_partition_erase_range(dfu_fs.part, 0, SPI_FLASH_SEC_SIZE) == ESP_OK)
        LOGI("Image released");
    else
        LOGE("Image release failed!");
}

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
    dfu_image_release();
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

// Производит запись во Flash
static bool dfu_flash_write(const esp_part_t *part, const void *data, uint32_t size)
{
    // Текущий адрес записи
    const auto address = dfu_progress.current;

    // Не более объявленного размера
    if (size > dfu_progress.maximum - address)
        return false;
    const auto offset = address + size;

    // Стирание секторов непосредственно перед записью
    while (dfu_erased_size < offset)
    {
        if (esp_partition_erase_range(part, dfu_erased_size, SPI_FLASH_SEC_SIZE) != ESP_OK)
        {
            LOGE("Erase failed at 0x%08x!", dfu_erased_size);
            return false;
        }
        dfu_erased_size += SPI_FLASH_SEC_SIZE;
    }

    // Запись
    if (esp_partition_write(part, address, data, size) != ESP_OK)
    {
        LOGE("Write failed at 0x%08x!", address);
        return false;
    }

    dfu_progress.current = offset;
    return true;
}

// Производит перенос файла образа в раздел
static bool dfu_file_transfer(dfu_stage_t stage, os_file_t &file, const esp_part_t *part)
{
    const auto size = file.size();

    // Копирование
    dfu_erase_reset(size);
    dfu_state_progress(stage);
    for (;;)
    {
        // Промежуточный буфер
        uint8_t buffer[128];
        // Байт к переносу
        auto transfer = size - dfu_progress.current;
        if (transfer <= 0)
            break;

        // Усечение до буфера
        if (transfer > sizeof(buffer))
            transfer = sizeof(buffer);

        // Чтение файла
        if (!file.read(buffer, transfer))
        {
            LOGE("Image read failed at %u!", dfu_progress.current);
            return false;
        }

        // Запись во Flash
        if (!dfu_flash_write(part, buffer, transfer))
            return false;

        dfu_state_progress(stage);
    }
    return true;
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
    // 1. Валидация образа
    {
        const auto stage = DFU_STAGE_UPLOAD;

        // Признак продолжение обновления
        const auto resume = dfu_state.step[stage] == DFU_STEP_READY;

        LOGI("Image validation...");
        dfu_state_step(stage, DFU_STEP_VERIFY);

        // Монтирование образа
        if (!dfu_fs.mount())
        {
            if (resume)
            {
                LOGE("Mount failed!");
                dfu_state_error(stage);
                return;
            }

            // Нормальная ситуация при старте
            LOGI("No image detected");
            dfu_state_reset();
            return;
        }

        // Обязательные файлы образа
        static const char * const FILES[] =
        {
            "/esp.bin",
            "/stm.bin",
            "/web.rom"
        };

        for (auto name : FILES)
        {
            // Проверка на наличие
            const auto file = dfu_fs.open(name);
            if (!file.opened())
            {
                LOGE("File %s not found!", name);
                dfu_state_error(stage);
                return;
            }

            // Проверка на размер
            if (file.size() <= 0)
            {
                LOGE("File %s is empty!", name);
                dfu_state_error(stage);
                return;
            }
        }

        LOGI("Image valid");
        dfu_state_succes(stage);
    }

    // 2. Перенос roms
    {
        const auto stage = DFU_STAGE_ROMFS;

        // Раздел назначения
        const auto part = fs_part_get();
        if (part == NULL)
        {
            LOGE("ROMFS partition not found!");
            dfu_state_error(stage);
            return;
        }

        // Исходный файл
        auto file = dfu_fs.open("/web.rom");
        const auto size = file.size();
        if (size > part->size)
        {
            LOGE("FS image too big!");
            dfu_state_error(stage);
            return;
        }

        LOGI("FS transfer...");
        fs_unmount();

        // Копирование
        if (!dfu_file_transfer(stage, file, part))
        {
            dfu_state_error(stage);
            return;
        }

        // Монтирование новой файловой системы
        dfu_state_step(stage, DFU_STEP_VERIFY);
        if (!fs_mount())
        {
            dfu_state_error(stage);
            return;
        }

        LOGI("FS transfer complete");
        dfu_state_succes(DFU_STAGE_ROMFS);
    }

    // 3. Перенос прошивки ESP
    {
        const auto stage = DFU_STAGE_ESP;

        // Раздел следующий после текущего OTA
        const auto part = esp_ota_get_next_update_partition(NULL);
        if (part == NULL)
        {
            LOGE("OTA partition not found!");
            dfu_state_error(stage);
            return;
        }

        // Исходный файл
        auto file = dfu_fs.open("/esp.bin");
        if (file.size() > part->size)
        {
            LOGE("ESP image too big!");
            dfu_state_error(stage);
            return;
        }

        LOGI("ESP transfer to %s...", part->label);

        // Копирование
        if (!dfu_file_transfer(stage, file, part))
        {
            dfu_state_error(stage);
            return;
        }

        // Проверка образа и смена загрузочного раздела
        dfu_state_step(stage, DFU_STEP_VERIFY);
        const auto result = esp_ota_set_boot_partition(part);
        if (result != ESP_OK)
        {
            LOGE("Set boot partition failed %d!", result);
            dfu_state_error(stage);
            return;
        }

        LOGI("ESP transfer complete");
        dfu_state_succes(stage);
    }

    // 4. Передача прошивки STM
    {
        const auto stage = DFU_STAGE_STM;

        LOGI("Wait STM boot enter...");
        // Переход в загрузчик
        auto &control = dfu_command_handler_boot_control;
        control.command.request.action = BOOT_ACTION_ENTER;
        control.execute();

        LOGI("STM in boot mode");

        // Исходный файл
        auto file = dfu_fs.open("/stm.bin");
        dfu_progress.reset(file.size());

        // Передача данных
        auto &data = dfu_command_handler_boot_data;
        auto &block = data.command.block;
        while (dfu_progress.current < dfu_progress.maximum)
        {
            // Байт к переносу
            auto avail = dfu_progress.maximum - dfu_progress.current;
            if (avail > sizeof(block.data))
                avail = sizeof(block.data);

            // Передача команды
            memcpy(&block.offset, &dfu_progress.current, sizeof(block.offset));
            data.command.transfer = avail;
            file.read(block.data, avail);
            data.execute();

            // Прогресс
            dfu_progress.current += avail;
            dfu_state_progress(stage);
        }

        LOGI("STM transfer complete");
        dfu_state_succes(stage);

        // Выход из загрузчика
        control.command.request.action = BOOT_ACTION_LEAVE;
        control.execute();
    }

    // Завершено
    dfu_image_release();
    dfu_token_set();
}

// Текст текущей версии
static const char DFU_VERSION[] =
    #include <version>
;

void dfu_init(void)
{
    // Сброс состояния
    strcpy(dfu_state.version, DFU_VERSION);
    dfu_state_reset();

    // Обработчики IPC
    core_handler_add(dfu_command_handler_state_get);
    core_handler_add(dfu_command_handler_boot_data);
    core_handler_add(dfu_command_handler_boot_control);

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

    // Запись
    if (!dfu_flash_write(dfu_fs.part, data, size))
        return false;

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
