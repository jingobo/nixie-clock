// Структура запроса команды передачи случайного числа
struct random_command_set_request_t final
{
    // Случайное число
    uint32_t value;

    // Провера полей
    bool check(void) const
    {
        return true;
    }
};

// Команда передачи случайного числа
class random_command_set_t final : public ipc_command_set_t<random_command_set_request_t>
{
public:
    // Конструктор по умолчанию
    random_command_set_t(void) : ipc_command_set_t(IPC_OPCODE_STM_RAND_SET)
    { }
};
