MEMORY { FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 2K  RAM (xrw) : ORIGIN = 0x20000000, LENGTH = 4K }
ENTRY(Reset_Handler)
_estack = ORIGIN(RAM) + LENGTH(RAM);
SECTIONS {
  .isr_vector : { KEEP(*(.isr_vector)) } > FLASH
  .text : { *(.text*) *(.rodata*) . = ALIGN(4); } > FLASH
  .data : { *(.data*) } > RAM AT > FLASH
  .bss : { *(.bss*) *(COMMON) } > RAM
  /DISCARD/ : { *(.ARM.exidx*) *(.comment) *(.ARM.attributes) }
}
ASSERT(SIZEOF(.data) == 0 && SIZEOF(.bss) == 0, "no static RAM")
