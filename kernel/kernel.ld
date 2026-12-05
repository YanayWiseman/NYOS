/* Both loaders read the entry address from the ELF header and jump to it. */
ENTRY(kernel_main)

/* Link NYX at 2 MiB in the identity-mapped boot address space. */
KERNEL_ADDRESS = 0x200000;

/* Separate loadable segments let the BIOS loader map code and data with different permissions. */
PHDRS
{
    text PT_LOAD FLAGS(5);   /* R-X */
    data PT_LOAD FLAGS(6);   /* RW- */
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
    } :data

    /* Reserve zero-initialized RAM for the tables and emergency stack.
     * NOLOAD keeps those zero bytes out of the file. Align to a 4 KiB page
     * so writable storage never shares a code page, even if .data is empty.
     */
    .bss ALIGN(0x1000) (NOLOAD) :
    {
        *(COMMON)
        *(.bss .bss.*)
    } :data

    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
