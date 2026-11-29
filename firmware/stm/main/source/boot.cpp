#include "esp.h"
#include "mcu.h"
#include "boot.h"
#include <proto/boot.inc.h>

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
                mcu_boot_run();
                break;
                
            default:
                command.response.success = false;
                break;
        }
        
        // Передача ответа
        transmit();
    }
} boot_command_handler_control;

void boot_init(void)
{
    esp_handler_add(boot_command_handler_control);
}
