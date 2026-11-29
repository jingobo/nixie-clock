#include "wdt.h"
#include "timer.h"
#include "system.h"

// Ключи для управления IWDG
#define WDT_KEY_CONFIG      0x5555
#define WDT_KEY_RELOAD      0xAAAA
#define WDT_KEY_START       0xCCCC

// Таймер сброса watchdog
static timer_t wdt_pulse_timer(wdt_pulse);

void wdt_start(void)
{
#ifdef NDEBUG
    // Конфигурирование IWDG (2 секунды)
    IWDG->KR = WDT_KEY_CONFIG;                                                  // Enable write access
        IWDG->PR = IWDG_PR_PR_0 | IWDG_PR_PR_1;                                 // Prescaler /32
        IWDG->RLR = FLSI_HZ / 16 - 1;                                           // Reload value
    IWDG->KR = WDT_KEY_START;                                                   // Enable watchdog
    IWDG->KR = WDT_KEY_RELOAD;                                                  // Reload period
#endif
}

void wdt_init(void)
{
    wdt_start();
    // Выставление задачи на сброс таймера (в два раза чаще чем частота таймера)
    wdt_pulse_timer.start_us(XM(1), TIMER_PRI_DEFAULT | TIMER_FLAG_LOOP);
}

void wdt_pulse(void)
{
#ifdef NDEBUG
    IWDG->KR = WDT_KEY_RELOAD;                                                  // Reload period
#endif
}
