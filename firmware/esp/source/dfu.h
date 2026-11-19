#ifndef __DFU_H
#define __DFU_H

#include <common.h>

// Инициализация модуля
void dfu_init(void);

// Результат начала загрузки образа
enum dfu_ack_t
{
    // Успешно
    DFU_ACK_OK,
    // Загрузка активна
    DFU_ACK_BUSY,
    // Не верный размер
    DFU_ACK_SIZE,
    // Ошибка Flash
    DFU_ACK_FLASH,
};

// Токен управления загрузкой
typedef const void * dfu_token_t;

// Начало загрузки
dfu_ack_t dfu_upload(dfu_token_t token, uint32_t size);
// Ввод части образа
bool dfu_upload_input(dfu_token_t token, const void *data, uint32_t size);

// Завершение загрузки
bool dfu_upload_fin(dfu_token_t token);
// Прерывание загрузки
void dfu_upload_abort(dfu_token_t token);

#endif // __DFU_H
