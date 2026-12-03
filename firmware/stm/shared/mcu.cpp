#include "io.h"
#include "mcu.h"
#include "timer.h"

// Внутрення функция инициализация системы тактирования (пришлось разогнать до 96МГц)
static bool mcu_init_rcc(void)
{
    // Запуск HSE
    RCC->CR &= ~RCC_CR_HSEBYP;                                                  // HSE bypass disable
    RCC->CR |= RCC_CR_HSEON;                                                    // HSE enable
    // Ожидание запуска HSE, 100 мС
    if (!timer_pool_ms([](void) -> bool
        {
            return RCC->CR & RCC_CR_HSERDY;                                     // Check HSE ready flag
        }, 100))
        return true;
    
    // Конфигурирование высокочастотной части системы тактирования
    mcu_reg_update_32(&RCC->CFGR,                                               // HPRE /1, AHB /1, APB1 /2, APB2 /1, PLLSRC HSE, PLLXTPRE /1, PLL x12, USBPRE /1.5
        // Value
        RCC_CFGR_HPRE_DIV1 | RCC_CFGR_PPRE1_DIV2 | RCC_CFGR_PPRE2_DIV1 |
        RCC_CFGR_PLLSRC | RCC_CFGR_PLLXTPRE_HSE | RCC_CFGR_PLLMULL12,
        // Mask
        RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2 | RCC_CFGR_PLLSRC |
        RCC_CFGR_PLLXTPRE | RCC_CFGR_PLLMULL | RCC_CFGR_USBPRE);
    
    // Запуск PLL и ожидание стабилизации, 2 мС
    RCC->CR |= RCC_CR_PLLON;                                                    // PLL enable
    if (!timer_pool_ms([](void) -> bool
        {
            return RCC->CR & RCC_CR_PLLRDY;                                     // Check PLL ready flag
        }))
        return true;
    
    mcu_reg_update_32(&FLASH->ACR, FLASH_ACR_LATENCY_1, FLASH_ACR_LATENCY);     // Flash latency 2 wait states
    // Переключение тактовой частоты
    mcu_reg_update_32(&RCC->CFGR, RCC_CFGR_SW_PLL, RCC_CFGR_SW);                // PLL select
    // Ожидание перехода на PLL, 1 мС
    if (!timer_pool_ms([](void) -> bool
        {
            return (RCC->CFGR & RCC_CFGR_SWS) == RCC_CFGR_SWS_PLL;              // Check PLL as system clock
        }))
        return true;
    
    timer_clk_pll();
    // Запуск CSS на HSE
    RCC->CR |= RCC_CR_CSSON;                                                    // CSS on HSE enable
    return false;
}

void mcu_init(void)
{
    // Сброс тактирования всей переферии
    RCC->AHBENR = 0;                                                            // Clock gate disable
    RCC->APB1ENR = 0;                                                           // Clock gate disable
    RCC->APB2ENR = 0;                                                           // Clock gate disable
    
    // Останов Watchdog при отладке
    DBGMCU->CR |= DBGMCU_CR_DBG_IWDG_STOP;                                      // Disable watchdog on debug
    // Тактирование DMA
    RCC->AHBENR |= RCC_AHBENR_DMA1EN;                                           // DMA1 clock enable

    // Инициализация таймеров
    timer_init();
    
    // Инициализация тактирования
    if (mcu_init_rcc())
        mcu_halt(MCU_HALT_REASON_RCC);
}

RAM_IAR
__noreturn void mcu_halt(mcu_halt_reason_t reason)
{
    UNUSED(reason); // TODO: куданить сохранить причину
    IRQ_CTX_DISABLE();
    while (true)
    { }
}

void mcu_mco_output(mcu_mco_source_t source)
{
    RCC->CFGR &= ~RCC_CFGR_MCO;
    switch (source)
    {
        case MCU_MCO_SOURCE_NONE:
            IO_PORT_CFG(IO_MCO, IO_MCO_OUTPUT_MODE);
            break;
        case MCU_MCO_SOURCE_SYS:
        case MCU_MCO_SOURCE_HSI:
        case MCU_MCO_SOURCE_HSE:
        case MCU_MCO_SOURCE_PLL:
            IO_PORT_CFG(IO_MCO, IO_MODE_OUTPUT_APP_50MHZ);
            RCC->CFGR |= source;
            break;
    }
}

// Ключ команды разрешения загрузчика
constexpr uint32_t MCU_BOOT_CMD_ALLOW = 0xDEADC0DE;

// Команда загручика
static __root __no_init uint32_t mcu_boot_cmd @ ".bcmd";

void mcu_boot_run(void)
{
    mcu_boot_cmd = MCU_BOOT_CMD_ALLOW;
    NVIC_SystemReset();
}

// Очистка причин сброса
static void mcu_clear_reset_reason(void)
{
    RCC->CSR |= RCC_CSR_RMVF_Msk;                                               // Clear reset reason
}

void mcu_main_run(void)
{
    mcu_boot_cmd = 0;
    mcu_clear_reset_reason();
    NVIC_SystemReset();
}

bool mcu_boot_allow(void)
{
    // Проверка ватчдога
    const auto is_wdt = (RCC->CSR & RCC_CSR_IWDGRSTF_Msk) != 0;                 // Check WDT reset reason
    if (is_wdt)
        mcu_clear_reset_reason();
    
    // Проверка команды
    const auto is_cmd = mcu_boot_cmd == MCU_BOOT_CMD_ALLOW;
    if (is_cmd)
        mcu_boot_cmd = 0;
    
    return is_wdt || is_cmd;
}
