ENTRY(_start)
PHDRS
{
	code PT_LOAD FLAGS(5);
	data PT_LOAD FLAGS(6);
}
SECTIONS
{
	. = 0x10000;
	.text : { *(.text) } :code
	. = 0x11000;
	.slot : { *(.slot) }
	. = 0x20000;
	.scratch (NOLOAD) : { *(.scratch) } :data
	.data : { *(.data) }
	.rodata : { *(.rodata) }
	/DISCARD/ : { *(.note*) *(.comment) }
}
