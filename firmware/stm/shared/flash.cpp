#include "mcu.h"
#include "nvic.h"
#include "flash.h"

// Производит разблокировку FPEC
RAM_IAR
static void flash_fpec_unlock(void)
{
    // Разблокировка FPEC
    FLASH->KEYR = 0x45670123;                                                   // Write first unlock key
    FLASH->KEYR = 0xCDEF89AB;                                                   // Write second unlock key
}

// Производит блокировку FPEC
RAM_IAR
static void flash_fpec_lock(void)
{
    FLASH->CR |= FLASH_CR_LOCK;                                                 // Set lock bit
}

// Ожидание завершения операции
RAM_IAR
static void flash_fpec_wait(void)
{
    // Ожидание занятости
    while ((FLASH->SR & FLASH_SR_BSY) != 0)                                     // Check busy flag
    { }
    
    // Проверка ошибок по заврешению операций во Flash
    if ((FLASH->SR & (FLASH_SR_WRPRTERR | FLASH_SR_PGERR)) != 0)
        mcu_halt(MCU_HALT_REASON_FLASH);
    
    // Сброс флагов прерывания
    FLASH->SR = FLASH_SR_EOP | FLASH_SR_WRPRTERR | FLASH_SR_PGERR;              // Clear interrupt pending flags
}

RAM_IAR
void flash_page_erase(const void *address)
{
    flash_fpec_unlock();
    
        // Стирание страницы
        FLASH->CR |= FLASH_CR_PER;                                              // Page erase
        
            WARNING_SUPPRESS(Pa039)
                FLASH->AR = (uint32_t)address;                                  // Taget page address
            WARNING_DEFAULT(Pa039)
            
            FLASH->CR |= FLASH_CR_STRT;                                         // Start operation
            
            // Ожидаем завершения операции
            flash_fpec_wait();
        
        FLASH->CR &= ~FLASH_CR_PER;                                             // Page erase end

    flash_fpec_lock();
}

RAM_IAR
void flash_page_write(const void *address, const void *source, uint32_t wsize)
{
    flash_fpec_unlock();
    
        // Программирование
        FLASH->CR |= FLASH_CR_PG;                                               // Flash programming

            // Источник и приёмник данных
            auto src = (uint16_t *)source;
            auto dst = (volatile uint16_t *)address;
            
            // Копирование
            for (; wsize > 0; wsize--, dst++, src++)
                *dst = *src;
            
            // Ожидаем завершения операции
            flash_fpec_wait();
        
        FLASH->CR &= ~FLASH_CR_PG;                                              // End flash programming

    flash_fpec_lock();
}
