#ifndef __WDT_H
#define __WDT_H

// Запуск таймера
void wdt_start(void);
// Инициализация модуля
void wdt_init(void);
// Сброс таймера
void wdt_pulse(void);

#endif // __WDT_H
