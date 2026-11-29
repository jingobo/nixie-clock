#include "nvic.h"
#include "flash.h"
#include "timer.h"
#include "storage.h"

#include <crc32.h>

// Версия хранилища (увеличивать при смене 
constexpr auto STORAGE_VERSION = 84374787;

// Секция инициализации хранилища
#define STORAGE_SECTION_DEF     ".storage_init"
// Секция данных хранилища
#define STORAGE_SECTION_DATA    "STORAGE_RO"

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

// Обновляет контрольную сумму хранилища
static void storage_cs_update(void)
{
    // Предвартиельный сброос
    storage_header.cs = 0;
    // Обновление контрольной суммы
    storage_header.cs = crc32(__sfb(STORAGE_SECTION), STORAGE_SIZE, CRC32_INIT);
}

// Таймер отложенного обновления данных во Flash
static timer_t storage_deffered_flush_timer([](void)
{
    // Размер данных хранилища в словах
    assert(STORAGE_SIZE <= FLASH_PAGE_SIZE);
    const auto WSIZE = STORAGE_SIZE % 2 != 0 ?
        STORAGE_SIZE / 2 + 1 :
        STORAGE_SIZE / 2 + 0;
    
    // Обновление контрольной суммы
    storage_cs_update();
    
    // Маскирование прерываний до нормального приоритета включительно
    nvic_irq_priority_mask(NVIC_IRQ_PRIORITY_DEFAULT);

        // Обновляет данные хранилища во Flash
        flash_page_erase(__sfb(STORAGE_SECTION_DATA));
        flash_page_write(__sfb(STORAGE_SECTION_DATA), __sfb(STORAGE_SECTION), WSIZE);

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
