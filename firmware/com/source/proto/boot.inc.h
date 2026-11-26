// Перечисление действий загрузчика
enum boot_action_t : uint8_t
{
    // Войти в загрузчик
    BOOT_ACTION_ENTER = 0,
    // Выйти из загрузчика
    BOOT_ACTION_LEAVE,
};

// Структура запроса команды управления загрузчиком
struct boot_command_control_request_t final
{
    // Действие
    boot_action_t action;
    
    // Провера полей
    bool check(void) const
    {
        return action <= BOOT_ACTION_LEAVE;
    }
};

// Структура ответа команды управления загрузчиком
struct boot_command_control_response_t final
{
    // Признак успеха
    bool success;
    
    // Провера полей
    bool check(void) const
    {
        return ipc_bool_check(success);
    }
};

// Команда управления загрузчиком
class boot_command_control_t final : public ipc_command_fixed_t<boot_command_control_request_t, boot_command_control_response_t>
{
public:
    // Конструктор по умолчанию
    boot_command_control_t(void) : ipc_command_fixed_t(IPC_OPCODE_STM_BOOT_CTRL)
    { }
};

// Команда передачи данных загрузчику
class boot_command_data_t final : public ipc_command_t
{
    // Размер поля смещения
    static constexpr auto OFFSET_SIZE = sizeof(uint16_t);
public:
    // Максимальный размер данных
    static constexpr auto DATA_SIZE = IPC_APL_SIZE * 3 - OFFSET_SIZE;

    // Блок данных
    struct
    {
        // Смещение данных
        uint16_t offset;
        // Блок данных
        uint8_t data[DATA_SIZE];
    } block;
    
    // Количество байт данных
    size_t transfer;
    
    // Конструктор по умолчанию
    boot_command_data_t(void) : ipc_command_t(IPC_OPCODE_STM_BOOT_DATA)
    { }
    
protected:
    // Получает размер буфера
    virtual size_t buffer_size(ipc_dir_t dir) const override
    {
        switch (dir)
        {
            case IPC_DIR_REQUEST:
                return sizeof(block);
                
            case IPC_DIR_RESPONSE:
                return OFFSET_SIZE;
                
            default:
                return ipc_command_t::buffer_size(dir);
        }
    }
    
    // Получает указатель буфера
    virtual const void * buffer_pointer(ipc_dir_t dir) const override
    {
        switch (dir)
        {
            case IPC_DIR_REQUEST:
            case IPC_DIR_RESPONSE:
                return &block;
                
            default:
                return ipc_command_t::buffer_pointer(dir);
        }
    }

    // Кодирование данных, возвращает количество записанных данных
    virtual size_t encode(ipc_dir_t dir) override
    {
        switch (dir)
        {
            case IPC_DIR_REQUEST:
                assert(transfer <= DATA_SIZE);
                return OFFSET_SIZE + transfer;
                
            default:
                return ipc_command_t::encode(dir);
        }
    }
    
    // Декодирование данных
    virtual bool decode(ipc_dir_t dir, size_t size) override
    {
        // Проверка данных
        switch (dir)
        {
            case IPC_DIR_REQUEST:
                if (size < OFFSET_SIZE)
                    return false;
                
                transfer = size - OFFSET_SIZE;
                return true;
                
            default:
                return ipc_command_t::decode(dir, size);
        }
    }
};
