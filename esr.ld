SECTIONS { . = 0x08011B30; .text : { KEEP(*(.entry)) *(.text*) *(.rodata*) } .bad : { *(.data*) *(.bss*) *(COMMON) }
 ASSERT(SIZEOF(.bad)==0,"no RAM sections allowed") ASSERT(. < 0x0801240C,"too large") }
