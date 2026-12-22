ENTRY(_start)
SECTIONS {
 . = 0;
 __image_start = .;
 .text : { KEEP(*(.text.start)) *(.text .text.*) }
 .rodata : { *(.rodata .rodata.*) }
 . = ALIGN(8);
 .rela.dyn : { __rela_start = .; *(.rela.dyn) *(.rela.*) __rela_end = .; }
 .data : { *(.data .data.*) *(.got .got.*) *(.got.plt) }
 . = ALIGN(16);
 __file_end = .;
 .bss : { __bss_start = .; *(.bss .bss.* COMMON) . = ALIGN(4096); __bss_end = .; }
 _end = .;
 /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.dynamic) *(.dynsym) *(.dynstr) *(.hash) *(.gnu.hash) *(.interp) }
}
