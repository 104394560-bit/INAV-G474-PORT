/*
*****************************************************************************
**
**  File        : stm32_flash_g474.ld
**
**  Abstract    : INAV linker script for STM32G474CE (512K Flash / 128K SRAM)
**
**  为什么自己写一份，而不用 Betaflight 的 stm32_flash_g474.ld：
**    * BF 的脚本 INCLUDE "stm32_flash_g4_split.ld"，并且把 Flash 拆成
**      FLASH(10K) / FLASH_CONFIG(8K) / FLASH1(496K) 三段，依赖 BF 自己的
**      段布局（.pg_registry 等）。本仓库只搬 BF 的 HAL，不搬 BF 的链接层，
**      INCLUDE 的目标文件不存在会直接 fatal。
**    * INAV 的 cmake 用 `-T` 原样引用脚本（不做预处理），并要求脚本里出现
**      FLASH / FLASH_CONFIG / FLASH1 / RAM / STACKRAM / FASTRAM / MEMORY_B1
**      这些 region 名与 __config_start / __config_end / _estack / _sidata 等
**      符号（见 cmake/stm32.cmake 与 config/config_eeprom.c）。
**    因此这里以 INAV 的 stm32_flash_f7_split.ld 为骨架，按 G474 的实际
**    存储组织重写，并去掉 F7 专有的 ITCM/tcm_code（G4 没有 ITCM）。
**
**  G474CE 存储组织（DBANK 双 Bank，页 2KB）：
**    0x08000000 - 0x08001FFF    8K  向量表 + 启动代码（实测只用 480B）
**    0x08002000 - 0x08003FFF    8K  config（4 个 2KB 页，按页擦除）
**    0x08004000 - 0x0807FFFF  496K  固件本体
**    0x20000000 - 0x20017FFF   96K  SRAM1(80K) + SRAM2(16K)，DMA 可访问
**    0x20018000 - 0x2001FFFF   32K  CCM SRAM，仅 CPU 可访问（栈/fastram 用）
**
**  预留区的压缩：最初把向量表区留了 16K、FLASH1 只有 488K；run#13 的 -O2
**  版本超出 FLASH1 64128 字节，把向量表区压到 8K 可以把 8K 还给代码区
**  （496K）。真正解决体积的是 -Os（见 cmake/stm32g4.cmake）。
**
*****************************************************************************
*/

/* Stack & Heap sizes */
_Min_Heap_Size = 0;
_Min_Stack_Size = 0x1800;

/* Entry Point */
ENTRY(Reset_Handler)

/* Specify the memory areas */
MEMORY
{
    FLASH (rx)         : ORIGIN = 0x08000000, LENGTH = 8K
    FLASH_CONFIG (r)   : ORIGIN = 0x08002000, LENGTH = 8K
    FLASH1 (rx)        : ORIGIN = 0x08004000, LENGTH = 496K

    RAM (rwx)          : ORIGIN = 0x20000000, LENGTH = 96K
    CCM (rwx)          : ORIGIN = 0x20018000, LENGTH = 32K

    MEMORY_B1 (rx)     : ORIGIN = 0x60000000, LENGTH = 0K
}

REGION_ALIAS("STACKRAM", CCM)
REGION_ALIAS("FASTRAM", CCM)

/* Highest address of the user mode stack */
_estack = ORIGIN(STACKRAM) + LENGTH(STACKRAM);    /* end of RAM */

/* Base address where the config is stored. */
__config_start = ORIGIN(FLASH_CONFIG);
__config_end = ORIGIN(FLASH_CONFIG) + LENGTH(FLASH_CONFIG);

/* Define output sections */
SECTIONS
{
  /* The startup code goes first into FLASH */
  .isr_vector :
  {
    . = ALIGN(4);
    PROVIDE (isr_vector_table_base = .);
    KEEP(*(.isr_vector)) /* Startup code */
    . = ALIGN(4);
  } >FLASH

  /* The program code and other data goes into FLASH1 (after the config area) */
  .text :
  {
    . = ALIGN(4);
    *(.text)           /* .text sections (code) */
    *(.text*)          /* .text* sections (code) */
    *(.rodata)         /* .rodata sections (constants, strings, etc.) */
    *(.rodata*)        /* .rodata* sections (constants, strings, etc.) */
    *(.glue_7)         /* glue arm to thumb code */
    *(.glue_7t)        /* glue thumb to arm code */
    *(.eh_frame)

    KEEP (*(.init))
    KEEP (*(.fini))

    . = ALIGN(4);
    _etext = .;        /* define a global symbols at end of code */
  } >FLASH1

  .ARM.extab   : { *(.ARM.extab* .gnu.linkonce.armextab.*) } >FLASH
  .ARM : {
    __exidx_start = .;
    *(.ARM.exidx*)
    __exidx_end = .;
  } >FLASH

  .preinit_array     :
  {
    PROVIDE_HIDDEN (__preinit_array_start = .);
    KEEP (*(.preinit_array*))
    PROVIDE_HIDDEN (__preinit_array_end = .);
  } >FLASH1
  .init_array :
  {
    PROVIDE_HIDDEN (__init_array_start = .);
    KEEP (*(SORT(.init_array.*)))
    KEEP (*(.init_array*))
    PROVIDE_HIDDEN (__init_array_end = .);
  } >FLASH1
  .fini_array :
  {
    PROVIDE_HIDDEN (__fini_array_start = .);
    KEEP (*(.fini_array*))
    KEEP (*(SORT(.fini_array.*)))
    PROVIDE_HIDDEN (__fini_array_end = .);
  } >FLASH1
  .pg_registry :
  {
    PROVIDE_HIDDEN (__pg_registry_start = .);
    KEEP (*(.pg_registry))
    KEEP (*(SORT(.pg_registry.*)))
    PROVIDE_HIDDEN (__pg_registry_end = .);
  } >FLASH1
  .pg_resetdata :
  {
    PROVIDE_HIDDEN (__pg_resetdata_start = .);
    KEEP (*(.pg_resetdata))
    PROVIDE_HIDDEN (__pg_resetdata_end = .);
  } >FLASH1
  .busdev_registry :
  {
    PROVIDE_HIDDEN (__busdev_registry_start = .);
    KEEP (*(.busdev_registry))
    KEEP (*(SORT(.busdev_registry.*)))
    PROVIDE_HIDDEN (__busdev_registry_end = .);
  } >FLASH1

  /* used by the startup to initialize data */
  _sidata = .;

  /* Initialized data sections goes into RAM, load LMA copy after code */
  .data :
  {
    . = ALIGN(4);
    _sdata = .;        /* create a global symbol at data start */
    *(.data)           /* .data sections */
    *(.data*)          /* .data* sections */

    . = ALIGN(4);
    _edata = .;        /* define a global symbol at data end */
  } >RAM AT> FLASH1

  /* Uninitialized data section */
  . = ALIGN(4);
  .bss :
  {
    /* This is used by the startup in order to initialize the .bss secion */
    _sbss = .;         /* define a global symbol at bss start */
    __bss_start__ = _sbss;
    *(.bss)
    *(SORT_BY_ALIGNMENT(.bss*))
    *(COMMON)

    . = ALIGN(4);
    _ebss = .;         /* define a global symbol at bss end */
    __bss_end__ = _ebss;
  } >RAM

  .fastram_bss (NOLOAD) :
  {
    __fastram_bss_start__ = .;
    *(.fastram_bss)
    *(SORT_BY_ALIGNMENT(.fastram_bss*))
    . = ALIGN(4);
    __fastram_bss_end__ = .;
  } >FASTRAM

  /* User_heap_stack section, used to check that there is enough RAM left */
  _heap_stack_end = ORIGIN(STACKRAM)+LENGTH(STACKRAM) - 8; /* 8 bytes to allow for alignment */
  _heap_stack_begin = _heap_stack_end - _Min_Stack_Size  - _Min_Heap_Size;
  . = _heap_stack_begin;
  ._user_heap_stack :
  {
    . = ALIGN(4);
    PROVIDE ( end = . );
    PROVIDE ( _end = . );
    . = . + _Min_Heap_Size;
    . = . + _Min_Stack_Size;
    . = ALIGN(4);
  } >STACKRAM = 0xa5

  /* MEMORY_bank1 section */
  .memory_b1_text :
  {
    *(.mb1text)        /* .mb1text sections (code) */
    *(.mb1text*)       /* .mb1text* sections (code)  */
    *(.mb1rodata)      /* read-only data (constants) */
    *(.mb1rodata*)
  } >MEMORY_B1

  /* Remove information from the standard libraries */
  /DISCARD/ :
  {
    libc.a ( * )
    libm.a ( * )
    libgcc.a ( * )
  }

  .ARM.attributes 0 : { *(.ARM.attributes) }
}
