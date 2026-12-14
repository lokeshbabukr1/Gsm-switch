/* CH32V003F4P6: 16 KB flash (last 1 KB = settings store), 2 KB RAM */
ENTRY(_start)
MEMORY
{
    FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 15K
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 2K
}
SECTIONS
{
    .init : { KEEP(*(.init)) } > FLASH
    .text : { . = ALIGN(4); *(.text*) *(.rodata*) *(.srodata*) . = ALIGN(4); } > FLASH
    .data : {
        . = ALIGN(4); _data_vma = .;
        *(.data*) *(.sdata*)
        . = ALIGN(4); _edata = .;
    } > RAM AT > FLASH
    _data_lma = LOADADDR(.data);
    .bss (NOLOAD) : {
        . = ALIGN(4); _sbss = .;
        *(.sbss*) *(.bss*) *(COMMON)
        . = ALIGN(4); _ebss = .;
    } > RAM
    PROVIDE(__global_pointer$ = ORIGIN(RAM) + 0x800);
    PROVIDE(_eusrstack = ORIGIN(RAM) + LENGTH(RAM));
    /* keep at least 400 bytes of RAM for the stack */
    ASSERT(_ebss <= _eusrstack - 400, "RAM: less than 400 bytes left for the stack")
    /DISCARD/ : { *(.comment) *(.riscv.attributes) *(.note*) *(.eh_frame*) }
}
