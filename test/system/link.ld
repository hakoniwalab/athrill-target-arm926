ENTRY(_start)
PHDRS
{
	code PT_LOAD FLAGS(5);
	data PT_LOAD FLAGS(6);
}
SECTIONS
{
	. = 0x10000;
	.text : { *(.text*) } :code
	.rodata : { *(.rodata*) } :code
	. = ALIGN(0x1000);
	.data : { *(.data*) } :data
	.bss : { *(.bss*) *(COMMON) } :data
	/DISCARD/ : { *(.note*) *(.comment) }
}
