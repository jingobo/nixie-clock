#include "io.h"
#include "mcu.h"
#include "led.h"
#include "esp.h"
#include "wdt.h"
#include "boot.h"
#include "nvic.h"
#include "neon.h"
#include "nixie.h"
#include "debug.h"
#include "event.h"
#include "screen.h"
#include "random.h"

#ifndef BOOT
    #include "rtc.h"
    #include "wifi.h"
    #include "temp.h"
    #include "light.h"
    #include "ntime.h"
    #include "storage.h"
    #include "display.h"
#endif

// Точка входа в приложение
__task __noreturn void main(void)
{
    IRQ_CTX_DISABLE();
    
    // Системные модули
    nvic_init();
    mcu_init();
    wdt_init();
#ifndef BOOT
    rtc_init();
#endif
    io_init();

    // Отладка
#ifndef NDEBUG
    debug_init();
#endif
    
    // Остальные модули
    esp_init();
    led_init();
    boot_init();
    neon_init();
    nixie_init();
    random_init();

#ifndef BOOT
    light_init();
    screen_init();
    display_init();
    
    // Сервисы
    wifi_init();
    ntime_init();
#endif
    
    // Обработка событий
    event_t::loop();
}

#ifndef NDEBUG
    // Обработчик минимального assert
    handler_cb_ptr main_assert = [](void)
    {
        __aeabi_assert(NULL, NULL, 0);
    };
#endif

#ifdef BOOT
    // Событие ранней инициализации
    extern "C"
    int __low_level_init(void)
    {
        // Проверка разрешения загрузчика
        if (mcu_boot_allow())
            return 1;
        
        // Адрес вектора прерываний прошивки
        const auto vtbl = (const nvic_vtbl_t *)BOOT_MAIN_ADDRESS;
        
        // Запуск WDT
        wdt_start();
        
        // Подготовка стека
        __set_MSP(vtbl->stack);
        // Подготовка вектора
        SCB->VTOR = BOOT_MAIN_ADDRESS;
        // Прыжок в прошивку
        vtbl->irq_handler[0]();
        
        // Для подавления предупреждения
        return 0;
    }
#endif
