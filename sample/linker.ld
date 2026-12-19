/* SPDX-License-Identifier: MIT */
OUTPUT_FORMAT("elf32-littlearm", "elf32-littlearm", "elf32-littlearm")
OUTPUT_ARCH(arm)

ENTRY(_start)

PHDRS
{
	text PT_LOAD FLAGS(5); /* R-X */
	data PT_LOAD FLAGS(6); /* RW- */
}

SECTIONS
{
	. = 0x40300000;
	.text : {
		*(.text)
		*(.text*)
	} :text

	.rodata : {
		*(.rodata)
		*(.rodata.*)
	} :text

	.data ALIGN(4) : {
		_data_start = .;
		*(.data)
		*(.data.*)
		. = ALIGN(4);
		_data_end = .;
	} :data

	.bss ALIGN(4) (NOLOAD) : {
		_bss_start = .;
		*(.bss)
		*(.bss.*)
		*(COMMON)
		. = ALIGN(4);
		_bss_end = .;
	}
}
