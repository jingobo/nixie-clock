#include "os.h"
#include "log.h"
#include "tool.h"

LOG_TAG_DECL("OS");

// --- Mutex --- //

os_mutex_t::os_mutex_t(void)
{
    mutex = xSemaphoreCreateRecursiveMutex();
    assert(OS_CHECK_HANDLE(mutex));
}

os_mutex_t::~os_mutex_t(void)
{
    if (OS_CHECK_HANDLE(mutex))
        vSemaphoreDelete(mutex);
}

RAM_GCC
void os_mutex_t::enter(void) const
{
    if (!xSemaphoreTakeRecursive(mutex, portMAX_DELAY))
        LOGE("Unable to enter mutex!");
}

RAM_GCC
void os_mutex_t::leave(void) const
{
    if (!xSemaphoreGiveRecursive(mutex))
        LOGE("Unable to leave mutex!");
}

// --- Event --- //

os_event_base_t::os_event_base_t(void) : queue(xQueueCreate(1, sizeof(queue_item_t)))
{
    assert(OS_CHECK_HANDLE(queue));
}

os_event_base_t::~os_event_base_t(void)
{
    if (OS_CHECK_HANDLE(queue))
        vQueueDelete(queue);
}

RAM_GCC
void os_event_base_t::set(void)
{
    queue_item_t item;
    xQueueSend(queue, &item, OS_TICK_MIN);
}

RAM_GCC
void os_event_base_t::set_isr(void)
{
    queue_item_t item;
    BaseType_t switch_task = pdFALSE;
    xQueueSendFromISR(queue, &item, &switch_task);
    if (switch_task)
        taskYIELD();
}

RAM_GCC
bool os_event_auto_t::wait(os_tick_t ticks)
{
    queue_item_t item;
    return xQueueReceive(queue, &item, ticks) > 0;
}

RAM_GCC
bool os_event_manual_t::wait(os_tick_t ticks)
{
    queue_item_t item;
    return xQueuePeek(queue, &item, ticks) > 0;
}

RAM_GCC
void os_event_manual_t::reset(void)
{
    queue_item_t item;
    xQueueReceive(queue, &item, OS_TICK_MIN);
}

RAM_GCC
void os_event_manual_t::reset_isr(void)
{
    queue_item_t item;
    BaseType_t switch_task;
    xQueueReceiveFromISR(queue, &item, &switch_task);
    if (switch_task)
        taskYIELD();
}

os_event_group_t::os_event_group_t(void) : handle(xEventGroupCreate())
{
    assert(OS_CHECK_HANDLE(handle));
}

os_event_group_t::~os_event_group_t(void)
{
    if (OS_CHECK_HANDLE(handle))
        vEventGroupDelete(handle);
}

RAM_GCC
void os_event_group_t::set(uint32_t bits)
{
    assert(bits > 0);
    xEventGroupSetBits(handle, bits);
}

RAM_GCC
void os_event_group_t::reset(uint32_t bits)
{
    assert(bits > 0);
    xEventGroupClearBits(handle, bits);
}

RAM_GCC
bool os_event_group_t::wait(uint32_t bits, bool all, os_tick_t ticks)
{
    assert(bits > 0);
    return xEventGroupWaitBits(handle, bits, pdFALSE, all ? pdTRUE : pdFALSE, ticks) > 0;
}

// --- Task --- //

os_task_base_t::os_task_base_t(const char * _name, bool _critical)
    : name(_name), critical(_critical)
{
    assert(name != NULL);
}

RAM_GCC
void os_task_base_t::task_routine(void *arg)
{
    ((os_task_base_t *)arg)->execute_wrapper();
    vTaskDelete(NULL);
}

// Оболочка для метода выполнения задачи
void os_task_base_t::execute_wrapper(void)
{
    volatile bool rst;
    // Выполнение
    execute();
    // Снятие флага выполнения
    mutex.enter();
        active = false;
        rst = restart;
        restart = false;
    mutex.leave();
    LOGI("Stopped \"%s\"...", name);
    // Если нужно задачу перезапустить
    if (rst && start())
        LOGI("Restarted \"%s\"...", name);
}

RAM_GCC
void os_task_base_t::delay(os_tick_t ticks)
{
    vTaskDelay(ticks);
}

bool os_task_base_t::start(bool auto_restart)
{
    auto result = false;
    mutex.enter();
        // Проверка активности задачи
        if (active)
        {
            if (auto_restart)
                restart = true;
        }
        else if (xTaskCreate(task_routine, name, 4096, this, OS_TASK_PRIORITY_NORMAL, NULL) != pdPASS)
            LOGI("Create \"%s\" failed!", name);
        else
        {
            LOGI("Started \"%s\"...", name);
            result = active = true;
        }
        LOGH();
    mutex.leave();
    if (critical && !result)
    {
        LOGE("Critical task \"%s\" run failed!", name);
        abort();
    }
    return result;
}

RAM_GCC
void os_task_base_t::priority_set(os_task_priority_t priority)
{
    vTaskPrioritySet(NULL, (unsigned)priority);
}

RAM_GCC
os_tick_t os_tick_get(void)
{
    return (os_tick_t)xTaskGetTickCount();
}

void os_fs_t::init(uint8_t id)
{
    // Поиск раздела по типу
    auto prt_iterator = esp_partition_find((esp_partition_type_t)0x40, (esp_partition_subtype_t)id, NULL);
    if (prt_iterator == NULL)
    {
        LOGE("Unable to find partition %d!", id);
        return;
    }

    // Получение указателя на раздел
    part = esp_partition_get(prt_iterator);
    assert(part != NULL);

    // Вывод информации о разделе
    tool_bts_buffer_t bts;
    tool_byte_to_string(part->size, bts);
    LOGI("Found partition %s, offset 0x%08x, size %s", part->label, part->address, bts);
}

bool os_fs_t::read(void *dest, size_t size, size_t offset)
{
    // Только в пределах раздела
    assert(ready());
    if (offset > part->size || size > part->size - offset)
        return false;

    sync.enter();
        auto result = esp_partition_read(part, offset, dest, size) == ESP_OK;
    sync.leave();
    return result;
}

