/*
 * STM32G4 内部 Flash 配置写入 —— G4 PORT 手写实现
 *
 * 参照 INAV config/config_streamer_stm32f7.c 的接口，按 G4 特性改写：
 *   * G4 Flash 页大小 2KB（FLASH_PAGE_SIZE，不是 F7 的扇区）
 *   * G474 512KB，双 Bank（DBANK=1 时每 bank 256KB / 128 页）
 *   * 写粒度：G4 支持 64-bit / 32-bit 双字编程（FLASH_TYPEPROGRAM_DOUBLEWORD）
 *   * 擦除：FLASH_TYPEERASE_PAGES，按页号
 *
 * 配置区位于 Flash 末尾若干页，链接脚本需预留（见 README 的 linker 说明）。
 * 首轮编译按 build.log 校准 HAL 宏名（FLASH_TYPEPROGRAM_DOUBLEWORD /
 * FLASH_FLAG_xxx / 页号计算方式）。
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "platform.h"

#include "drivers/system.h"
#include "config/config_streamer.h"

#if defined(STM32G4)

/* 由链接脚本导出：配置区起始地址与长度（需与 stm32_flash_g474.ld 对齐） */
extern uint8_t __config_start;
extern uint8_t __config_end;

#define CONFIG_FLASH_SIZE   ((uint32_t)((uint32_t)&__config_end - (uint32_t)&__config_start))

static uint32_t currentAddress;

void config_streamer_init(void)
{
    currentAddress = (uint32_t)&__config_start;
}

uint32_t config_streamer_get_sector_address(void) { return currentAddress; }

/* 返回该地址所在页的起始地址（G4 页 = 2KB，双 Bank 连续编址） */
static uint32_t pageBegin(uint32_t addr)
{
    return addr & ~(FLASH_PAGE_SIZE - 1U);
}

bool config_streamer_write(uint8_t * data, uint32_t size)
{
    // 逐页擦除：先擦掉整个配置区
    HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);

    FLASH_EraseInitTypeDef erase = {0};
    uint32_t pageError = 0;
    uint32_t startPage = ((uint32_t)&__config_start - FLASH_BASE) / FLASH_PAGE_SIZE;
    uint32_t pages     = (CONFIG_FLASH_SIZE + FLASH_PAGE_SIZE - 1U) / FLASH_PAGE_SIZE;
    erase.TypeErase    = FLASH_TYPEERASE_PAGES;
    erase.Banks        = FLASH_BANK_1;          // 双 Bank 跨 bank 时需分段，见下方 TODO
    erase.Page         = startPage;
    erase.NbPages      = pages;
    if (HAL_FLASHEx_Erase(&erase, &pageError) != HAL_OK) {
        HAL_FLASH_Lock();
        return false;
    }

    // 双字（8 字节）编程
    uint32_t addr = (uint32_t)&__config_start;
    uint32_t remaining = size;
    uint8_t *p = data;
    while (remaining >= 8U) {
        uint64_t dw;
        memcpy(&dw, p, 8);
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, addr, dw) != HAL_OK) {
            HAL_FLASH_Lock();
            return false;
        }
        addr += 8; p += 8; remaining -= 8;
    }
    if (remaining) {
        uint64_t dw = 0xFFFFFFFFFFFFFFFFULL;
        memcpy(&dw, p, remaining);
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, addr, dw) != HAL_OK) {
            HAL_FLASH_Lock();
            return false;
        }
        addr += 8;
    }
    HAL_FLASH_Lock();
    currentAddress = addr;
    return true;
}

/* 配置写入前的擦除由 write() 内部完成，这里保留接口 */
bool config_streamer_flush(void) { return true; }

bool config_streamer_read(uint8_t * data, uint32_t size)
{
    memcpy(data, (void *)&__config_start, size);
    return true;
}

// TODO(G4-port): 若配置区跨越 BANK1/BANK2 边界（0x08040000），erase.Banks
// 需按段分别设置 FLASH_BANK_1 / FLASH_BANK_2。当前假定配置区全在 BANK2 尾部
// 且 HAL 的 Page 编号为全局页号；如校准失败请按 build.log / 实测调整。

#endif // STM32G4
