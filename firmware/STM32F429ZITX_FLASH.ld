/*==============================================================================
  链接脚本：STM32F429ZITx Flash (2048KB) / RAM (192KB)
  无 .ioc 方案，纯手动编写
==============================================================================*/

ENTRY(Reset_Handler)

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 2048K
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 192K
}

/* 堆栈大小 */
_stack_size  = 0x400;   /* 1KB 主堆栈 */
_heap_size   = 0x200;   /* 512B 堆 */

/* newlib _sbrk() 所需符号：保留给 MSP 堆栈的大小 */
_Min_Stack_Size = _stack_size;

/*------------------------------------------------------------------------------
  段定义
------------------------------------------------------------------------------*/
SECTIONS
{
    /* 中断向量表 + 代码 */
    .isr_vector :
    {
        . = ALIGN(4);
        _sidata = LOADADDR(.data);
        KEEP(*(.isr_vector))
        *(.text*)
        *(.rodata*)
        . = ALIGN(4);
        _etext = .;
    } > FLASH

    /* 已初始化数据（Flash -> RAM） */
    .data :
    {
        . = ALIGN(4);
        _sdata = .;
        *(.data)
        *(.data*)
        . = ALIGN(4);
        _edata = .;
    } > RAM AT > FLASH

    /* 未初始化数据（BSS，RAM 中清零） */
    .bss :
    {
        . = ALIGN(4);
        _sbss = .;
        __bss_start__ = _sbss;
        *(.bss)
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        _ebss = .;
        __bss_end__ = _ebss;
    } > RAM

    /* 堆栈 */
    . = ALIGN(8);
    _end = .;
    PROVIDE(end = .);

    . = _end + _heap_size;
    _heap_start = _end;
    _heap_end = .;

    . = ALIGN(8);
    _estack = ORIGIN(RAM) + LENGTH(RAM);    /* 栈顶：RAM 结束地址 */
    _sstack = _estack - _stack_size;

    .stack (NOLOAD):
    {
        . = ALIGN(8);
        . += _stack_size;
    } > RAM

    /* 调试信息（不占用 Flash） */
    /DISCARD/ :
    {
        *(.ARM.exidx*)
    }
}