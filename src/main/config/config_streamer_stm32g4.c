/*
 * STM32G4 内部 Flash 配置写入 —— 只实现 impl 层
 *
 * INAV 的结构（见 config/config_streamer.c）：
 *   通用逻辑（init/start/write/flush/finish/status）在 config_streamer.c 里，
 *   各 MCU 只提供三个 impl 函数：
 *       config_streamer_impl_unlock()
 *       config_streamer_impl_lock()
 *       config_streamer_impl_write_word(c, buffer)
 *   run#6 的报错 "conflicting types for config_streamer_init" 就是因为我第一版
 *   把通用层的函数也自己实现了一遍。本文件已按 F7 实现（config_streamer_stm32f7.c）
 *   的结构重写，只保留 impl 层。
 *
 * G4 Flash 组织（STM32G474CE，512KB，DBANK=1 双 Bank）：
 *   Bank1: 0x08000000 - 0x0803FFFF   128 页 × 2KB
 *   Bank2: 0x08040000 - 0x0807FFFF   128 页 × 2KB
 *   页大小 FLASH_PAGE_SIZE = 0x800 (2KB)
 *   config 区由链接脚本的 FLASH_CONFIG region 决定（BF 的 g4 split ld 里
 *   = 0x08004000, 8KB，落在 Bank1 第 8 页起），并已导出
 *   __config_start / __config_end，与 INAV config_eeprom.c 的用法一致。
 *
 * 编程粒度：G4 只支持 64-bit 双字编程（FLASH_TYPEPROGRAM_DOUBLEWORD），
 * 因此 config_streamer.h 里对 G4 把 CONFIG_STREAMER_BUFFER_SIZE 设为 8
 * （由 patch_common_headers.sh 注入），下方有编译期校验。
 */

#include <string.h>

#include "platform.h"

#include "drivers/system.h"
#include "config/config_streamer.h"

#if defined(STM32G4) && !defined(CONFIG_IN_RAM) && !defined(CONFIG_IN_EXTERNAL_FLASH)

#if CONFIG_STREAMER_BUFFER_SIZE != 8
#error "STM32G4 requires CONFIG_STREAMER_BUFFER_SIZE == 8 (64-bit double-word programming)"
#endif

void config_streamer_impl_unlock(void)
{
    HAL_FLASH_Unlock();
}

void config_streamer_impl_lock(void)
{
    HAL_FLASH_Lock();
}

/* 地址落在哪个 Bank。config 区（0x08004000）恒在 Bank1，但写成通用形式，
 * 以免以后把配置区挪到 Bank2 时静默出错。 */
static uint32_t getBankForAddress(uint32_t address)
{
#if defined(FLASH_BANK_2)
    return (address < (FLASH_BASE + FLASH_BANK_SIZE)) ? FLASH_BANK_1 : FLASH_BANK_2;
#else
    return FLASH_BANK_1;
#endif
}

int config_streamer_impl_write_word(config_streamer_t *c, config_streamer_buffer_align_type_t *buffer)
{
    if (c->err != 0) {
        return c->err;
    }

    /* 跨到新的一页时先擦除该页（与 F7 impl 同样的策略） */
    if ((c->address % FLASH_PAGE_SIZE) == 0) {
        const uint32_t offset = c->address - FLASH_BASE;

        FLASH_EraseInitTypeDef erase = {
            .TypeErase = FLASH_TYPEERASE_PAGES,
            .Banks     = getBankForAddress(c->address),
            .Page      = (offset % FLASH_BANK_SIZE) / FLASH_PAGE_SIZE,
            .NbPages   = 1,
        };

        uint32_t pageError = 0;
        if (HAL_FLASHEx_Erase(&erase, &pageError) != HAL_OK) {
            return -1;
        }
    }

    uint64_t value;
    memcpy(&value, buffer, sizeof(value));

    if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, c->address, value) != HAL_OK) {
        return -2;
    }

    c->address += CONFIG_STREAMER_BUFFER_SIZE;
    return 0;
}

#endif // STM32G4
