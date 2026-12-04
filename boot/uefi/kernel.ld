ENTRY(kernel_main)

KERNEL_ADDRESS = 0x200000;

PHDRS
{
    text PT_LOAD FLAGS(5);   /* R-X */
}

SECTIONS
{
    . = KERNEL_ADDRESS;

    .text ALIGN(0x1000) :
    {
        *(.text .text.*)
        *(.rodata .rodata.*)
    } :text

    .data ALIGN(0x1000) :
    {
        *(.data .data.*)
        *(COMMON)
        *(.bss .bss.*)
    } :text          /* keep everything in one PT_LOAD for V1 */

    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}