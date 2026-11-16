// Этап обновления
enum dfu_stage_t : uint8_t
{
    // Простой
    DFU_STAGE_IDLE = 0,
    // Загрузка файла
    DFU_STAGE_UPLOAD,
    // Проверка образа
    DFU_STAGE_VERIFY,
    // Запись образа ROMFS
    DFU_STAGE_ROMFS,
    // Запись прошивки ESP
    DFU_STAGE_ESP,
    // Запись прошивки STM
    DFU_STAGE_STM,
    // Завершено успешно
    DFU_STAGE_DONE,
    // Завершено с ошибкой
    DFU_STAGE_ERROR,
};

// Структура состояния обновления
struct dfu_state_t
{
    // Текущий этап
    dfu_stage_t stage;
    // Прогресс текущего этапа
    uint8_t progress;

    // Конструктор по умолчанию
    dfu_state_t(void) : stage(DFU_STAGE_IDLE), progress(0)
    { }

    // Провера полей
    bool check(void) const
    {
        return stage <= DFU_STAGE_ERROR && 
               progress <= 100;
    }
};

// Команда запроса состояния обновления
class dfu_command_state_get_t : public ipc_command_get_t<dfu_state_t>
{
public:
    // Конструктор по умолчанию
    dfu_command_state_get_t(void) : ipc_command_get_t(IPC_OPCODE_ESP_DFU_STATE_GET)
    { }
};
