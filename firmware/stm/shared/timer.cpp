#include "wdt.h"
#include "nvic.h"
#include "timer.h"
#include "system.h"

// Тип данных для хранения пероида в тиках
typedef uint16_t timer_period_t;

// Декларирование значения периода
#define TIMER_PERIOD_DECLARE(x)     ((timer_period_t)(x))
// Сырое значение периода для аппаратного таймера
#define TIMER_PERIOD_RAW            TIMER_PERIOD_DECLARE(-1)
// Минимальный пероид в тиках
#define TIMER_PERIOD_MIN            TIMER_PERIOD_DECLARE(2)
// Максимальный пероид в тиках
#define TIMER_PERIOD_MAX            (TIMER_PERIOD_RAW / 2)

// Списки таймеров
static struct
{
    // Запущенные
    list_template_t<timer_wrap_t> active;
    // Сработавшие
    list_template_t<timer_wrap_t> raised;
} timer_list;

// Общее количество тиков
static uint32_t timer_ticks_total = 0;

// Последнее значение регистра CNT (для прерывания)
static timer_period_t timer_isr_cnt = 0;
// Последнее значение регистра CNT (для количества тиков)
static __no_init timer_period_t timer_ticks_cnt;

// Событие вызова обработчиков сработавших таймеров
event_t timer_t::call_event(call_event_cb);

// Установка нового значения для регистра захвата/сравнения
RAM_IAR
static void timer_ccr_inc(timer_period_t delta)
{
    delta += (timer_period_t)TIM3->CNT;
    // Установка регистра CCR1
    TIM3->CCR1 = delta;                                                         // Update CC1 value
    // Сброс флага прерывания
    TIM3->SR &= ~TIM_SR_CC1IF;                                                  // Clear IRQ CC1 pending flag
}

// Производит расчет количества тиков относительно предыдущего вызова
RAM_IAR
static uint32_t timer_cnt_delta(timer_period_t &cnt)
{
    auto result = (timer_period_t)TIM3->CNT;
    result -= cnt;
    cnt += result;
    return result;
}

// Производит обновление общего количества тиков
RAM_IAR
static void timer_ticks_total_update()
{
    // Целая часть накопления мС
    static timer_period_t remain = 0;
    
    // Прескалер мС
    constexpr uint32_t MS_PRESCALER = TIMER_FREQUENCY_HZ / 1000;
    // Прошло тиков
    const auto dx = timer_cnt_delta(timer_ticks_cnt);
    
    // Учет целой части
    timer_ticks_total += dx / MS_PRESCALER;
    
    // Учет остатка
    remain += dx % MS_PRESCALER;
    if (remain < MS_PRESCALER)
        return;
    
    remain -= MS_PRESCALER;
    timer_ticks_total++;
}

void timer_t::start(uint32_t interval, timer_flag_t flags)
{
    // Проверка аргументов
    assert(interval > 0);
    
    // Отключаем все прерывания
    IRQ_SAFE_ENTER();
        // Добавление с общий список
        if (active.unlinked())
            active.link(timer_list.active, (flags & TIMER_FLAG_HEAD) ?
                LIST_SIDE_HEAD :
                LIST_SIDE_LAST);
        
        // Текущее время
        auto dx = (timer_period_t)TIM3->CNT;
        dx -= timer_isr_cnt;
        current = interval + dx;
        
        // Период
        reload = (flags & TIMER_FLAG_LOOP) != 0 ? 
            interval : 
            0;
        
        // Вызов из прерывания?
        call_from_irq = (flags & TIMER_FLAG_CIRQ) != 0;

        // Форсирование срабатывания прерывания
        timer_ccr_inc(TIMER_PERIOD_MIN);
    // Восстановление прерываний
    IRQ_SAFE_LEAVE();
}

void timer_t::start_hz(float_t hz, timer_flag_t flags)
{
    assert(hz >= TIMER_HZ_MIN);
    assert(hz <= TIMER_HZ_MAX);
    start((uint32_t)(TIMER_FREQUENCY_HZ / hz + 0.5), flags);
}

void timer_t::start_us(uint32_t us, timer_flag_t flags)
{
    assert(us >= TIMER_US_MIN);
    start(us / TIMER_US_PER_TICK, flags);
}

void timer_t::stop(void)
{
    // Отключаем все прерывания
    IRQ_SAFE_ENTER();
        // Удаление из списков
        active.unlink_try();
        raised.unlink_try();
    // Восстановление прерываний
    IRQ_SAFE_LEAVE();
}

void timer_t::call_event_cb(void)
{
    // Отключаем все прерывания
    IRQ_SAFE_ENTER();
        for (;;)
        {
            // Первый из списка
            const auto wrap = timer_list.raised.head();
            if (wrap == nullptr)
                break;
            
            auto &timer = wrap->timer;
            // Снятие до вызова обработчика
            wrap->unlink();
            // Обработка тика таймера
            IRQ_CTX_RESTORE();
                timer.handler();
            IRQ_CTX_DISABLE();
        }
    // Восстановление прерываний
    IRQ_SAFE_LEAVE();
}

RAM_IAR
IRQ_ROUTINE
void timer_t::interrupt_htim(void)
{
    // Опрделеение разницы времени в тиках
    const auto dx = timer_cnt_delta(timer_isr_cnt);
    
    // Общее количество тиков
    timer_ticks_total_update();
    
    // Обработка таймеров
    bool event_raise = false;
    auto ccr = TIMER_PERIOD_MAX;
    for (auto wrap = timer_list.active.head(); wrap != NULL;)
    {
        auto &timer = wrap->timer;
        if (timer.current <= dx)
        {
            // Генерирование события
            if (timer.call_from_irq)
                // ...прямо из прерывания
                timer.handler();
            else
            {
                // ...в основной нити
                event_raise = true;
                if (timer.raised.unlinked())
                    timer.raised.link(timer_list.raised);
            }
            
            if (timer.reload <= 0)
            {
                // Отключение
                wrap = (timer_wrap_t *)wrap->unlink();
                continue;
            }
            
            // Определяем сколько времени прошляпили
            auto dt = dx - timer.current;
            // Нормализация пропавшего времени до значения перезагрузки
            while (dt >= timer.reload)
                dt -= timer.reload;
            // Обновление интервала значением перезагрузки
            timer.current = timer.reload;
            // Вычитаем нормализированное потерянное время
            timer.current -= dt;
        }
        else
            timer.current -= dx;
        
        // Определение времени следующего срабатывания аппаратного таймера
        if (ccr > timer.current)
            ccr = timer.current;
        
        // Переход к следующему таймеру
        wrap = LIST_ITEM_NEXT(wrap);
    }
    
    // Рассчет времени следующего срабатывания
    if (ccr < TIMER_PERIOD_MIN)
        ccr = TIMER_PERIOD_MIN;
    
    // Установка регистра CCR1
    timer_ccr_inc(ccr);
    
    // Генерация события
    if (event_raise)
        call_event.raise();
}

// Производит расчет прескалера таймера по частоте
constexpr uint32_t timer_psc(uint32_t f)
{
    return f / TIMER_FREQUENCY_HZ - 1;
}

// Выполняет действия после смены прескалера таймера
static void timer_psc_apply(void)
{
    timer_ticks_cnt = 0;
    TIM3->EGR = TIM_EGR_UG;                                                     // Prescaler apply
}

void timer_init(void)
{
    // Тактирование и сброс таймера
    RCC->APB1ENR |= RCC_APB1ENR_TIM3EN;                                         // TIM3 clock enable
    RCC->APB1RSTR |= RCC_APB1RSTR_TIM3RST;                                      // TIM3 reset
    RCC->APB1RSTR &= ~RCC_APB1RSTR_TIM3RST;                                     // TIM3 unreset
    // Конфигурирование таймера
    TIM3->CCMR1 = TIM_CCMR1_OC1M_0 | TIM_CCMR1_OC1M_1;                          // CC1 output, CC1 Fast off, CC1 preload off, CC1 mode Toggle (011)
    TIM3->PSC = timer_psc(FMCU_STARTUP_HZ);                                     // Prescaler (frequency)
    TIM3->ARR = TIMER_PERIOD_RAW;                                               // Max period
    TIM3->DIER = TIM_DIER_CC1IE;                                                // CC1 IRQ enable
    // Конфигурирование прерываний
    nvic_irq_enable(TIM3_IRQn);                                                 // TIM3 IRQ enable
    nvic_irq_priority_set(TIM3_IRQn, NVIC_IRQ_PRIORITY_HIGHEST);                // Middle TIM3 IRQ priority
    // Старт аппаратного таймера
    timer_psc_apply();
    timer_ccr_inc(TIMER_PERIOD_MAX);
    TIM3->CR1 |= TIM_CR1_CEN;                                                   // TIM enable
}

void timer_clk_pll(void)
{
    TIM3->PSC = timer_psc(FMCU_NORMAL_HZ);                                      // Prescaler (frequency)
    timer_psc_apply();
}

uint32_t timer_tick_get(void)
{
    // Отключаем все прерывания
    IRQ_SAFE_ENTER();
    
        // Обновление тиков
        timer_ticks_total_update();
        // Сохранение результата
        const auto result = timer_ticks_total;
        
    // Восстановление прерываний
    IRQ_SAFE_LEAVE();
    
    return result;
}

bool timer_pool_ms(bool (* pool)(void), uint32_t delay)
{
    const auto start = timer_tick_get();
    do
    {
        if (pool())
            return true;
        
        wdt_pulse();
    } while (timer_tick_get() - start <= delay);
    
    return false;
}
