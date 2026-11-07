#include "romfs.h"

// Проверка пути
RAM_GCC
bool romfs_t::check_path(const char *path)
{
    if (path == NULL)
        return false;
    auto size = strlen(path);
    return size > 0 && size < PATH_SIZE_MAX;
}

RAM_GCC
bool romfs_t::reader_t::handle_t::read(void *dest, size_t size)
{
    // Если файл не открыт
    if (!opened())
        // Допускаем без assert, хоть и подозрительно
        return false;
    // Если запрашивают больше чем есть
    if (size > fsize - offset)
        // Допускаем без assert, хоть и подозрительно
        return false;
    if (reader->read(dest, size, base + offset))
    {
        offset += size;
        return true;
    }
    return false;
}

RAM_GCC
bool romfs_t::reader_t::handle_t::seek(size_t offset)
{
    // Если файл не открыт
    if (!opened())
        // Допускаем без assert, хоть и подозрительно
        return false;
    // Если смещение больше чем файл
    if (offset > fsize)
        // Допускаем без assert, хоть и подозрительно
        return false;
    this->offset = offset;
    return true;
}

bool romfs_t::reader_t::mount(void)
{
    mounted = false;
    auto crc = CRC32_INIT;
    for (size_t offset = 0;;)
    {
        // Читаем заголовок
        if (!read(&header, sizeof(header), offset))
            return false;
        
        // Размер пути
        const auto psize = strnlen(header.path, PATH_SIZE_MAX);
        if (psize >= PATH_SIZE_MAX)
            return false;
        
        // Если достигли конца
        if (psize <= 0)
            return mounted = header.size == crc;

        // Контрольная сумма заголовка
        crc = crc32(&header, sizeof(header), crc);
        offset += sizeof(header_t);
        
        // Размер файла
        const auto fsize = header.size_pads();
        if (fsize < header.size || fsize + offset < offset)
            return false;
        
        // Контрольная сумма файла
        for (auto remain = fsize; remain > 0;)
        {
            uint8_t buffer[64];
            auto part = remain;
            if (part > sizeof(buffer))
                part = sizeof(buffer);
            
            // Чтение файла
            if (!read(buffer, part, offset))
                return false;
            
            // Учет контрольной суммы
            crc = crc32(buffer, part, crc);
            offset += part;
            remain -= part;
        }
    }
}

romfs_t::reader_t::handle_t romfs_t::reader_t::open(const char *path)
{
    if (!check_path(path))
        return handle_t();
    
    // Поиск заголовка
    for (size_t offset = 0; mounted;)
    {
        // Читаем заголовок
        if (!read(&header, sizeof(header), offset))
            break;
        offset += sizeof(header_t);
        
        // Если достигли конца
        if (strlen(header.path) <= 0)
            break;
        
        // Проверяем путь
        if (strcmp(header.path, path) != 0)
        {
            // Переход к следующему файлу
            offset += header.size_pads();
            continue;
        }
        
        // Нашли
        return handle_t(*this, offset, header.size);
    }
    
    // Фиаско
    return handle_t();
}

bool romfs_t::builder_t::write_crc(const void *source, size_t size)
{
    // Обновление контрольной суммы
    crc = crc32(source, size, crc);
    // Запись
    return write(source, size);
}

bool romfs_t::builder_t::file_new(const char *path, size_t size)
{
    // Проверка аргументов
    assert(check_path(path));
    // Инициалзиация заголовка
    header_t header(path, size);
    // Определяем количество падов
    pads = header.pads();
    // Запись заголовка
    return write_crc(&header, sizeof(header));
}

bool romfs_t::builder_t::file_write(const void *source, size_t size)
{
    // Проверка аргументов
    assert(source != NULL);
    // Запись напрямую
    return write_crc(source, size);
}

bool romfs_t::builder_t::file_finalize(void)
{
    // Под пады
    pads_t dummy;
    memory_clear(dummy, sizeof(dummy));

    // Запись
    return write_crc(dummy, pads);
}

bool romfs_t::builder_t::total_finalize(void)
{
    // Терминальный заголовок
    header_t header(crc);
    // Запись заголовка
    return write(&header, sizeof(header));
}
