#include "esp.h"
#include "timer.h"
#include "random.h"
#include <proto/random.inc.h>

// Текущее состояние регистра
static uint32_t random_state = 0x6D2B79F5;
// Количество первых пропускаемых значений
static uint8_t random_skip = 16;

// Переводит состояние регистра в слующее значение
static void random_state_shift(void)
{
    random_state += 0x9E3779B9;
}

uint32_t random_get(uint32_t max)
{
    // На всякий
    if (max <= 1)
        return 0;
    
    // Пропуск первых значений
    for (; random_skip > 0; random_skip--)
        random_state_shift();
    
    random_state_shift();
    
    auto result = random_state;
    result ^= result >> 16;
    result *= 0x21F0AAAD;
    result ^= result >> 15;
    result *= 0x735A2D97;
    result ^= result >> 15;
    
    return (uint32_t)(((uint64_t)result * max) >> 32);
}

// Обработчик команды передачи случайного числа
static class random_command_handler_set_t : public ipc_responder_template_t<random_command_set_t>
{
protected:
    // Событие обработки данных
    virtual void work(bool idle) override final
    {
        if (idle)
            return;

        // Подмешиваем полученное число по битам
        random_state ^= command.request.value;
        random_state_shift();

        // Передача ответа
        transmit();
    }
} random_command_handler_set;

void random_init(void)
{
    esp_handler_add(random_command_handler_set);
}
