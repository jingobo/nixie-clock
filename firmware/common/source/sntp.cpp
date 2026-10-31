#include "sntp.h"

// Переворачивает байты местами
static void sntp_memswp(void *data, size_t size)
{
    size_t s2x = size / 2;
    uint8_t *buf = (uint8_t *)data;
    for (size_t i = 0; i < s2x; i++)
    {
        auto tmp = buf[i];
        buf[i] = buf[size - i - 1];
        buf[size - i - 1] = tmp;
    }
}

// Получает признак первичной синхронизации
static bool sntp_stratum_is_primary(uint8_t x)
{
    return x == 1;
}

// Получает признак вторичной синхронизации
static bool sntp_stratum_is_secondary(uint8_t x)
{
    return x > 1 && x < 16;
}

void sntp_time_t::ready(void)
{
    sntp_memswp(&seconds, sizeof(seconds));
    sntp_memswp(&fraction, sizeof(fraction));
}

void sntp_time_t::add_us(uint64_t us)
{
    // Микросекунды в доли 2^-32 секунды
    const auto total = fraction + (us << 32) / 1000000;
    fraction = (uint32_t)total;
    seconds += (uint32_t)(total >> 32);
}

bool sntp_time_t::datetime_get(datetime_t &dest) const
{
    uint64_t utc_seconds = seconds;
    // Если дата переполнена
    if ((seconds & 0x80000000) == 0)
        utc_seconds += 0x0100000000;
    // Округление по дробной части
    if (fraction >= 0x80000000)
        utc_seconds++;

    return datetime_t::utc_from_seconds(utc_seconds, dest);
}

bool sntp_packet_t::ready(void)
{
    // Подготовка
    time.ready();
    sntp_memswp(&delay, sizeof(delay));
    sntp_memswp(&dispersion, sizeof(dispersion));
    sntp_memswp(&reference_id, sizeof(reference_id));
    
    // Проверка
    return (mode == SNTP_MODE_SERVER) &&
           (version > 2) &&
           (status != SNTP_STATUS_ALARM) &&
           (sntp_stratum_is_primary(stratum) || sntp_stratum_is_secondary(stratum));
}

void sntp_packet_t::stamp_set(const sntp_time_t &stamp)
{
    time.tx = stamp;
    time.tx.ready();
}

bool sntp_packet_t::stamp_equals(const sntp_time_t &stamp) const
{
    return time.initial.seconds == stamp.seconds &&
           time.initial.fraction == stamp.fraction;
}
