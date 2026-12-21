tf_back = 0x800edc4c;
SECTIONS {
  . = 0x803ee140;
  .all : {
    *(.text.entry) *(.text*) *(.rodata*) *(.data*) *(.sdata*) *(.sbss*) *(.bss*) *(COMMON)
    . = ALIGN(32);
    tf_card = .;
    . += 0x30000;
    . = ALIGN(32);
    tf_end = .;
    LONG(0)
  }
  /DISCARD/ : { *(.comment) *(.eh_frame*) *(.gnu.attributes) }
}
