#include <stdint.h>
#include "../include/nyos/nyos_boot_info.h"

_Noreturn void kernel_main(const struct nyos_boot_info* boot_info)
{
    if (boot_info == 0 || boot_info->magic != NYOS_BOOT_INFO_MAGIC || boot_info->version != NYOS_BOOT_INFO_VERSION || 
        boot_info->size < sizeof(struct nyos_boot_info) || boot_info->memory_map_address == 0 || boot_info->memory_map_entry_count == 0)
    {
        while (1)
        {
            __asm__ __volatile__("cli; hlt");
        }
    }
    // The UEFI loader should have disabled interrupts before jumping here.
    while (1)
    {
        __asm__ __volatile__("hlt");
    }
}