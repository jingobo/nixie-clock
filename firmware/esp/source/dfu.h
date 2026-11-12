#ifndef __DFU_H
#define __DFU_H

#include <common.h>

// Результат начала загрузки образа
enum dfu_result_t
{
    // Успешно
    DFU_RESULT_OK,
    // Загрузка уже идет
    DFU_RESULT_BUSY,
    // Не верный размер
    DFU_RESULT_INVALID,
    // Размер больше раздела
    DFU_RESULT_TOO_BIG,
    // Ошибка Flash/раздела
    DFU_RESULT_FLASH,
};

// Токен управления загрузкой
typedef const void * dfu_token_t;

// Инициализация модуля
void dfu_init(void);

// Начало загрузки образа указанного размера
dfu_result_t dfu_begin(dfu_token_t token, uint32_t size);
// Завершение загрузки
bool dfu_end(dfu_token_t token);

// Запись очередной части образа
bool dfu_write(dfu_token_t token, const void *data, uint32_t size);
// Прерывание загрузки
void dfu_abort(dfu_token_t token);

#endif // __DFU_H
