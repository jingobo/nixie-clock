// Перечисление этапов обновления
enum dfu_stage_t : uint8_t
{
    // Загрузка файла
    DFU_STAGE_UPLOAD = 0,
    // Запись образа ROMFS
    DFU_STAGE_ROMFS,
    // Запись прошивки ESP
    DFU_STAGE_ESP,
    // Запись прошивки STM
    DFU_STAGE_STM,
};

// Количество этапов обновления
constexpr const uint8_t DFU_STAGE_COUNT = 4;

// Значение шага при простое (минимальный процент)
constexpr const uint8_t DFU_STEP_IDLE = 0;
// Значение шага при завершении (максимальный процент)
constexpr const uint8_t DFU_STEP_READY = 100;
// Значение шага при дополнительной проверке
constexpr const uint8_t DFU_STEP_VERIFY = DFU_STEP_READY + 1;
// Значение шага при отрицательном результате
constexpr const uint8_t DFU_STEP_FAILED = DFU_STEP_VERIFY + 1;
// Значение шага при положительном результате
constexpr const uint8_t DFU_STEP_SUCCESS = DFU_STEP_FAILED + 1;

// Структура состояния обновления
struct dfu_state_t final
{
    // Признак активности процесса
    bool active;
    // Значения шагов по этапам
    uint8_t step[DFU_STAGE_COUNT];
    // Версия ПО
    char version[16];

    // Провера полей
    bool check(void) const
    {
        for (auto i = 0; i < DFU_STAGE_COUNT; i++)
            if (step[i] > DFU_STEP_SUCCESS)
                return false;

        return ipc_bool_check(active) &&
               ipc_string_length(version, sizeof(version)) > 2;
    }
};

// Команда запроса состояния обновления
class dfu_command_state_get_t final : public ipc_command_get_t<dfu_state_t>
{
public:
    // Конструктор по умолчанию
    dfu_command_state_get_t(void) : ipc_command_get_t(IPC_OPCODE_ESP_DFU_STATE_GET)
    { }
};
