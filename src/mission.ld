OUTPUT_ARCH(mips)
ENTRY(h3_start)
SECTIONS {
 . = 0x10000000;
 .image : {
    KEEP(*(.start)) *(.text*) *(.rodata*) *(.data*) *(.sdata*)
    . = ALIGN(MAX(16, ALIGNOF(.bss)));
 }
 .bss (NOLOAD) : {
   __bss_start = .;
   *(.bss*) *(.sbss*) *(COMMON)
   . = ALIGN(16);
   regular_end = .;
   . = ABSOLUTE(0x10400040);
   *(.directory)
   directory_end = .;
   . = ABSOLUTE(0x104e0000);
   *(.pool)
   . = ALIGN(16);
   . += 0x30000;
   __stack_top = .;
 }
 __bss_end = .;
 ASSERT(regular_end <= 0x10400000, "image exceeds game base")
 ASSERT(directory_end <= 0x1046a2d0, "index overlaps constants")
 ASSERT(__bss_end < 0x10f00000, "application memory exceeded")
 /DISCARD/ : { *(.MIPS.abiflags) *(.reginfo) *(.pdr) *(.comment) *(.note*) *(.eh_frame*) }
}
