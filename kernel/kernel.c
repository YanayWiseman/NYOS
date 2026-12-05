#include <stdint.h>
#include "../boot/include/nyos/nyos_boot_info.h"

// Write one character to QEMU's debug console.
static void DebugPutChar(char Character)
{
    __asm__ __volatile__("outb %0, $0xE9" : : "a"(Character));
}

// Write a string to QEMU's debug console.
static void DebugPrint(const char* Message)
{
    while (*Message != '\0')
    {
        DebugPutChar(*Message);
        ++Message;
    }
}

_Noreturn void kernel_main(const struct nyos_boot_info* boot_info)
{
    DebugPrint("NYOS: Kernel entry reached!\r\n");

    if (boot_info == 0)
    {
        DebugPrint("NYOS ERROR: BootInfo pointer is NULL!\r\n");
        goto Halt;
    }

    DebugPrint("NYOS: BootInfo pointer is not NULL.\r\n");

    if (boot_info->magic != NYOS_BOOT_INFO_MAGIC)
    {
        DebugPrint("NYOS ERROR: Invalid BootInfo magic!\r\n");
        goto Halt;
    }

    if (boot_info->version != NYOS_BOOT_INFO_VERSION)
    {
        DebugPrint("NYOS ERROR: Invalid BootInfo version!\r\n");
        goto Halt;
    }

    if (boot_info->size < sizeof(struct nyos_boot_info))
    {
        DebugPrint("NYOS ERROR: Invalid BootInfo size!\r\n");
        goto Halt;
    }

    if (boot_info->memory_map_address == 0 ||
        boot_info->memory_map_entry_count == 0)
    {
        DebugPrint("NYOS ERROR: Invalid memory map!\r\n");
        goto Halt;
    }

    DebugPrint("NYOS: BootInfo validated successfully!\r\n");
    DebugPrint("NYOS: UEFI handoff successful!\r\n");

Halt:
    while (1)
    {
        __asm__ __volatile__("cli; hlt");
    }
}