#include "../boot/include/nyos/nyos_boot_info.h"
#include "arch/x86_64/cpu.h"
#include "debug.h"

_Noreturn void kernel_main(const struct nyos_boot_info* boot_info)
{
    debug_write("NYX: Kernel entry reached!\r\n");

    if (boot_info == 0)
    {
        debug_write("NYX ERROR: BootInfo pointer is NULL!\r\n");
        goto Halt;
    }

    debug_write("NYX: BootInfo pointer is not NULL.\r\n");

    if (boot_info->magic != NYOS_BOOT_INFO_MAGIC)
    {
        debug_write("NYX ERROR: Invalid BootInfo magic!\r\n");
        goto Halt;
    }

    if (boot_info->version != NYOS_BOOT_INFO_VERSION)
    {
        debug_write("NYX ERROR: Invalid BootInfo version!\r\n");
        goto Halt;
    }

    if (boot_info->size < sizeof(struct nyos_boot_info))
    {
        debug_write("NYX ERROR: Invalid BootInfo size!\r\n");
        goto Halt;
    }

    if (boot_info->memory_map_address == 0 ||
        boot_info->memory_map_entry_count == 0)
    {
        debug_write("NYX ERROR: Invalid memory map!\r\n");
        goto Halt;
    }

    const char* handoff_message;
    switch (boot_info->firmware_type)
    {
        case NYOS_FIRMWARE_BIOS:
            handoff_message = "NYX: BIOS handoff successful!\r\n";
            break;
        case NYOS_FIRMWARE_UEFI:
            handoff_message = "NYX: UEFI handoff successful!\r\n";
            break;
        default:
            debug_write("NYX ERROR: Invalid firmware type!\r\n");
            goto Halt;
    }

    debug_write("NYX: BootInfo validated successfully!\r\n");
    debug_write(handoff_message);

Halt:
    cpu_halt_forever();
}
