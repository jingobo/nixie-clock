#ifndef __OS_H
#define __OS_H

#include "system.h"
#include <romfs.h>
#include <esp_partition.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/timers.h>
#include <freertos/event_groups.h>

// Тип для тиков
typedef TickType_t os_tick_t;

// Минимальное количество тиков
#define OS_TICK_MIN                 0
// Максимальное количество тиков
#define OS_TICK_MAX                 portMAX_DELAY
// Минимальное количество мС
#define OS_MS_MIN                   portTICK_PERIOD_MS
// Перевод мС в тики FreeRTOS
#define OS_MS_TO_TICKS(ms)          ((ms) / portTICK_PERIOD_MS)

// Проверка хэндла на валидность
#define OS_CHECK_HANDLE(handle)     ((handle) != NULL)

// Класс обёртка для мютекса
class os_mutex_t
{
    // Мьютекс для синхронизации
    xSemaphoreHandle mutex;
public:
    // Конструктор по умолчанию
    os_mutex_t(void);
    // Деструктор
    ~os_mutex_t(void);

    // Вход
    void enter(void) const;
    // Выход
    void leave(void) const;
};

// Базовый класс событи¤
class os_event_base_t
{
protected:
    // Очередь используемая для имитации события
    const xQueueHandle queue;
    // Элемент очереди
    typedef uint8_t queue_item_t;
public:
    // Конструктор по умолчанию
    os_event_base_t(void);
    // Деструктор
    ~os_event_base_t(void);

    // Установка события
    void set(void);
    void set_isr(void);

    // Ожидание события
    virtual bool wait(os_tick_t ticks = OS_TICK_MAX) = 0;
};

// Событие с автосбросом
class os_event_auto_t : public os_event_base_t
{
public:
    // Ожидание события
    virtual bool wait(os_tick_t ticks = OS_TICK_MAX) override final;
};

// Событие с ручным сбросом
class os_event_manual_t : public os_event_base_t
{
public:
    // Ожидание события
    virtual bool wait(os_tick_t ticks = OS_TICK_MAX) override final;

    // Сброс события
    void reset(void);
    void reset_isr(void);
};

// Групповое событие
class os_event_group_t
{
    // Дескриптор группового события
    const EventGroupHandle_t handle;
public:
    // Конструктор по умолчанию
    os_event_group_t(void);
    // Деструктор
    ~os_event_group_t(void);

    // Установка/Сброс битов события
    void set(uint32_t bits);
    void reset(uint32_t bits);

    // Ожидание указанных бит
    bool wait(uint32_t bits, bool all = true, os_tick_t ticks = OS_TICK_MAX);
};

// Приоритеты задач
enum os_task_priority_t
{
    OS_TASK_PRIORITY_IDLE = 0,
    OS_TASK_PRIORITY_NORMAL = 1,
    OS_TASK_PRIORITY_CRITICAL = 4,
};

// Оболочка для задач FreeRTOS
class os_task_base_t
{
    // Флаг активности задачи
    bool active = false;
    // Флаг перезапуска задачи
    bool restart = false;
    // Имя задачи
    const char * const name;
    // Является ли задача критической
    const bool critical;

    // Оболочка для метода выполнения задачи
    void execute_wrapper(void);
    // Низкоуровневый обработчик задачи
    static void task_routine(void *arg);
protected:
    // Конструктор по умолчанию
    os_task_base_t(const char * _name, bool _critical = false);

    // Обработчик задачи
    virtual void execute(void) = 0;
    // Задержка на указанное количество тиков
    void delay(os_tick_t ticks);
public:
    // Мьютекс для синхронизации
    const os_mutex_t mutex;

    // Запуск задачи
    bool start(bool auto_restart = false);

    // Получает, выполняется ли задача
    bool running(void) const
    {
        return active;
    }

    // Устанока приоритета текущей выполняемой задачи
    static void priority_set(os_task_priority_t priority);
};

// Получает текущее количество тиков с момента запуска
os_tick_t os_tick_get(void);

// Для сокращения
typedef esp_partition_t esp_part_t;
// Дескрипатор файла
typedef romfs_t::reader_t::handle_t os_file_t;

// Реализация читальщика файловой системы
class os_fs_t final : public romfs_t::reader_t
{
    // Мютекс синхронизации
    os_mutex_t sync;
protected:
    // Низкоуровневое чтение по указанному смещению
    virtual bool read(void *dest, size_t size, size_t offset) override;

public:
    // Указатель на системный раздел
    const esp_part_t *part = NULL;

    // Производит инициализацию раздела
    void init(uint8_t id);

    // Получает признак готовности раздела
    bool ready() const
    {
        return part != NULL;
    }

    // Монтирование раздела
    bool mount(void)
    {
        return ready() &&
               reader_t::mount();
    }
};

#endif // __OS_H
