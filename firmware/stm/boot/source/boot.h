#ifndef __BOOT_H
#define __BOOT_H

// Адрес основонй прошивки
constexpr auto BOOT_MAIN_ADDRESS = 0x08004000;

// Инициализация модуля
void boot_init(void);

#endif // __BOOT_H
