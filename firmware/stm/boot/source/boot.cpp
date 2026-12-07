#include "esp.h"
#include "mcu.h"
#include "boot.h"
#include "nvic.h"
#include "flash.h"
#include "timer.h"
#include "screen.h"
#include "random.h"
#include <proto/boot.inc.h>

// Буфер записываемой страницы
static __no_init union
{
    // Данные
    uint8_t data[FLASH_PAGE_SIZE];
    // Выравнивание
    uint16_t align[FLASH_PAGE_WSIZE];
} boot_page_buffer;

// Параметры записи
static __no_init struct
{
    // Текущее смещение
    uint32_t offset;
    // Записано байт страницы
    uint32_t written;
    // Адрес записываемой страницы
    const void *page;
    
    // Сброс в начальное состояние
    void reset(void)
    {
        page = NULL;
        offset = 0;
    }
    
    // Производит выгрузку текущей страницы
    void flush(void)
    {
        if (page == NULL || written <= 0)
            return;
        
        assert(written <= FLASH_PAGE_SIZE);
        
        // Округление до слова
        if (written % 2 != 0)
            written++;
        
        // Перевод в слова
        written /= 2;
        
        // Маскирование прерываний до нормального приоритета включительно
        nvic_irq_priority_mask(NVIC_IRQ_PRIORITY_DEFAULT);

            // Обновляет данные хранилища во Flash
            flash_page_erase(page);
            flash_page_write(page, boot_page_buffer.data, written);

        // Размаскирование всех прерываний
        nvic_irq_priority_mask(NVIC_IRQ_PRIORITY_HIGHEST);
        
        // Страница выгружена
        page = NULL;
    }
} boot_writter;

// Таймер отложенного сброса МК
static timer_t boot_reset_timer(mcu_main_run);

// Обработчик команды управления загрузчиком
static class boot_command_handler_control_t final : public ipc_responder_template_t<boot_command_control_t>
{
protected:
    // Событие обработки данных
    virtual void work(bool idle) override
    {
        if (idle)
            return;
        
        // Заполняем ответ
        switch (command.request.action)
        {
            case BOOT_ACTION_ENTER:
                // Уже в загрузчике
                esp_pool_increase();
                boot_writter.reset();
                command.response.success = true;
                break;

            case BOOT_ACTION_LEAVE:
                // Выход через задежку
                boot_writter.flush();
                command.response.success = true;
                boot_reset_timer.start_us(XK(1500));
                break;
                
            default:
                command.response.success = false;
                break;
        }
        
        // Передача ответа
        transmit();
    }
} boot_command_handler_control;

// Сцена загрузчика
static class boot_scene_t : public screen_scene_t
{
    // Источник данных для лмап
    class nixie_source_t : public nixie_model_t::source_t
    {
    protected:
        // Событие присоединения к цепочке
        virtual void attached(void) override final
        {
            // Базовый метод
            source_t::attached();
            // Первое обновление
            update();
        }
        
    public:
        // Обновление состояния
        void update(void)
        {
            for (hmi_rank_t i = NIXIE_COUNT - 1; i > 0; i--)
                out_set(i, out_get(i - 1));
                
            out_set(0, nixie_data_t(HMI_SAT_MAX, (uint8_t)random_get(NIXIE_DIGIT_SPACE), true));
        }
    } nixie_source;
    
    // Источник данных для неонок
    class neon_source_t : public neon_model_t::source_t
    {
    protected:
        // Событие присоединения к цепочке
        virtual void attached(void) override final
        {
            // Базовый метод
            source_t::attached();

            // Включение всех
            for (hmi_rank_t i = 0; i < NEON_COUNT; i++)
                out_set(i, HMI_SAT_MAX);
        }
    } neon_source;
    
    // Источник данных для светодиодов
    class led_source_t : public led_model_t::source_t
    {
    protected:
        // Событие присоединения к цепочке
        virtual void attached(void) override final
        {
            // Базовый метод
            source_t::attached();
            
            // Всем один цвет
            for (hmi_rank_t i = 0; i < LED_COUNT; i++)
                out_set(i, HMI_COLOR_RGB_RED);
        }

    } led_source;
    
    // Текущий фрейм
    uint32_t frame = 0;
    
protected:
    // Обновление сцены
    virtual void refresh(void) override final
    {
        // Базовый метод
        screen_scene_t::refresh();
        
        // Количество фреймов на половину секунды
        constexpr const auto FRAME_COUNT = HMI_FRAME_RATE / 12;
        
        // Прескалер на половину секунды
        frame++;
        if (frame % FRAME_COUNT != 0)
            return;
        
        nixie_source.update();
    }
    
public:
    // Конструктор по умолчанию
    boot_scene_t(void)
    {
        nixie.attach(nixie_source);
        neon.attach(neon_source);
        led.attach(led_source);
    }
} boot_scene;

// Обработчик команды передачи данных загрузчику
static class boot_command_handler_data_t final : public ipc_responder_template_t<boot_command_data_t>
{
protected:
    // Событие обработки данных
    virtual void work(bool idle) override
    {
        if (idle)
            return;

        // Блок данных
        auto &block = command.block;
        
        for (;;)
        {
            // Декодирование смещения (LE)
            uint32_t offset = 0;
            memcpy(&offset, block.offset, sizeof(block.offset));
            
            // Пропуск если повтор
            if (offset != boot_writter.offset)
                break;
            
            // Перенос данных
            for (auto readed = 0; command.transfer > 0;)
            {
                // Установка страницы
                if (boot_writter.page == NULL)
                {
                    boot_writter.written = 0;
                    boot_writter.page = (uint8_t *)BOOT_MAIN_ADDRESS + boot_writter.offset;
                }
                
                // Доступно в буфере страницы
                auto avail = FLASH_PAGE_SIZE - boot_writter.written;
                if (avail <= 0)
                {
                    boot_writter.flush();
                    continue;
                }
                
                // Байт к переносу
                if (avail > command.transfer)
                    avail = command.transfer;
                
                // Копирование в буфер страницы
                memcpy(boot_page_buffer.data + boot_writter.written, block.data + readed, avail);
                
                // Сдвиг указателей
                readed += avail;
                command.transfer -= avail;
                boot_writter.offset += avail;
                boot_writter.written += avail;
            }
            break;
        }
        
        // Передача ответа
        transmit();
    }
} boot_command_handler_data;

void boot_init(void)
{
    esp_handler_add(boot_command_handler_data);
    esp_handler_add(boot_command_handler_control);
    screen.scene_set(boot_scene);
    boot_writter.reset();
}
