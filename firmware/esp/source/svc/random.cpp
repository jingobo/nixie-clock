#include <core.h>
#include "random.h"
#include <proto/random.inc.h>

// Период передачи случайного числа [мС]
constexpr const uint32_t RANDOM_PERIOD = 100;

// Обработчик команды передачи случайного числа
static class random_command_handler_set_t final : public ipc_requester_template_t<random_command_set_t>
{
protected:
    // Событие обработки данных
    virtual void work(bool idle) override final
    {
        if (!idle)
            return;

        // Ожидание периода
        if (tick_get() - transmit_time_get() < RANDOM_PERIOD)
            return;

        // Сборка и передача
        command.request.value = esp_random();
        transmit();
    }
public:
    // Конструктор по умолчанию
    random_command_handler_set_t(void) : ipc_requester_template_t(RANDOM_PERIOD)
    { }
} random_command_handler_set;

void random_init(void)
{
    core_handler_add(random_command_handler_set);
}
