#include "mcu.h"
#include "nvic.h"
#include "event.h"
#include "timer.h"
#include "system.h"
#include "storage.h"

// Версия хранилища (увеличивать при смене 
constexpr auto STORAGE_VERSION = 84374787;

// Секция инициализации хранилища
#define STORAGE_SECTION_DEF     ".storage_init"
// Секция данных хранилища
#define STORAGE_SECTION_DATA    ".storage_data"

// Обявление секций
SECTION_DECL(STORAGE_SECTION)
SECTION_DECL(STORAGE_SECTION_DEF)
SECTION_DECL(STORAGE_SECTION_DATA)

// Размер данных хранилища
constexpr auto STORAGE_SIZE = __sfs(STORAGE_SECTION);

// Заголовок хранилища
volatile struct
{
    uint32_t cs;
    uint32_t size;
    uint32_t version;
} storage_header @ STORAGE_SECTION = 
{
    .cs = 0,
    .size = STORAGE_SIZE,
    .version = STORAGE_VERSION
};

// Ожидание завершения операции
RAM_IAR
static void storage_fpec_wait(void)
{
    // Ожидание занятости
    while ((FLASH->SR & FLASH_SR_BSY) != 0)                                     // Check busy flag
    { }
    
    // Проверка ошибок по заврешению операций во Flash
    if ((FLASH->SR & (FLASH_SR_WRPRTERR | FLASH_SR_PGERR)) != 0)
        mcu_halt(MCU_HALT_REASON_FLASH);
    
    // Сброс флагов прерывания
    FLASH->SR = FLASH_SR_EOP | FLASH_SR_WRPRTERR | FLASH_SR_PGERR;              // Clear interrupt pending flags
}

// Обновляет данные хранилища во Flash
RAM_IAR
static void storage_flash_update(void)
{
    // Разблокировка FPEC
    FLASH->KEYR = 0x45670123;                                                   // Write first unlock key
    FLASH->KEYR = 0xCDEF89AB;                                                   // Write second unlock key

        // Стирание страницы
        FLASH->CR |= FLASH_CR_PER;                                              // Page erase
        {
            FLASH->AR = (uint32_t)__sfb(STORAGE_SECTION_DATA);                  // Taget page address
            FLASH->CR |= FLASH_CR_STRT;                                         // Start operation
            
            // Ожидаем завершения операции
            storage_fpec_wait();
        }
        FLASH->CR &= ~FLASH_CR_PER;                                             // Page erase end

        // Программирование
        FLASH->CR |= FLASH_CR_PG;                                               // Flash programming
        {
            // Размер секции хранилища
            static volatile auto SIZE = STORAGE_SIZE;
            
            // Источник и приёмник данных
            auto source = (uint16_t *)__sfb(STORAGE_SECTION);
            auto dest = (volatile uint16_t *)__sfb(STORAGE_SECTION_DATA);
            
            // Копирование
            for (auto i = SIZE / sizeof(uint16_t); i > 0; i--, dest++, source ++)
                *dest = *source;
            
            // Ожидаем завершения операции
            storage_fpec_wait();
        }
        FLASH->CR &= ~FLASH_CR_PG;                                              // End flash programming
    
    // Блокировка FPEC
    FLASH->CR |= FLASH_CR_LOCK;                                                 // Set lock bit
}

// Обновляет контрольную сумму хранилища
static void storage_cs_update(void)
{
    // Предвартиельный сброос
    storage_header.cs = 0;
    
    // Данные секции
    const auto data = (uint8_t *)__sfb(STORAGE_SECTION);
    
    // Расчет
    auto crc = UINT32_MAX;
    for (size_t i = 0; i < STORAGE_SIZE; i++)
    {
        crc ^= data[i];
        for (auto j = 0; j < 8; j++)
            crc = (crc >> 1) ^ (0xEDB88320 & (uint32_t)(-(int32_t)(crc & 1)));
    }

    // Обновление контрольной суммы
    storage_header.cs = crc ^ UINT32_MAX;
}

// Таймер отложенного обновления данных во Flash
static timer_t storage_deffered_flush_timer([](void)
{
    storage_cs_update();
    
    // Маскирование прерываний до нормального приоритета включительно
    nvic_irq_priority_mask(NVIC_IRQ_PRIORITY_DEFAULT);

        storage_flash_update();

    // Размаскирование всех прерываний
    nvic_irq_priority_mask(NVIC_IRQ_PRIORITY_HIGHEST);
});

void storage_modified(void)
{
    // 5 секунд
    storage_deffered_flush_timer.start_us(XM(5));
}

// Производит загрузку значений по умолчанию
static void storage_load_defaults(void)
{
    memcpy(__sfb(STORAGE_SECTION), __sfb(STORAGE_SECTION_DEF), STORAGE_SIZE);
}

// Обработчик ранней инициализации
extern "C"
int __low_level_init(void)
{
    // Загрузка из ПЗУ
    memcpy(__sfb(STORAGE_SECTION), __sfb(STORAGE_SECTION_DATA), STORAGE_SIZE);
    
    // Инициализировать секции
    constexpr auto RESULT = 1;
    
    // Валидация размера
    if (storage_header.size != STORAGE_SIZE)
    {
        storage_load_defaults();
        return RESULT;
    }

    // Валидация версии
    if (storage_header.version != STORAGE_VERSION)
    {
        storage_load_defaults();
        return RESULT;
    }
    
    // Валидация контрольной суммы
    const auto cs = storage_header.cs;
    storage_cs_update();
    if (cs != storage_header.cs)
        storage_load_defaults();
    
    return RESULT;
}
