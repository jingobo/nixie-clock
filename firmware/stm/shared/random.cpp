#include "random.h"

// Текущее состояние регистра
static uint32_t random_state = 0x6D2B79F5;
// Количество первых пропускаемых значений
static uint8_t random_skip = 16;
// Входной регистр шума
static uint32_t random_noise = 0;
// Количество шумовых бит
static uint8_t  random_noise_bits = 0;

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

void random_noise_bit(bool bit)
{
    random_noise <<= 1;
    random_noise |= bit ? 1 : 0;

    if (++random_noise_bits < 32)
        return;
    
    // Подмешиваем накопленный шум в состояние
    random_state ^= random_noise;
    random_state_shift();

    random_noise = 0;
    random_noise_bits = 0;
}
