#include "../boot/include/nyos/nyos_boot_info.h"
#include "arch/x86_64/cpu.h"
#include "arch/x86_64/idt.h"
#include "arch/x86_64/gdt.h"
#include "debug.h"

_Noreturn void kernel_main(const struct nyos_boot_info* boot_info)
{
    debug_writeln("NYX: Kernel entry reached!");

    if (boot_info == 0)
    {
        debug_writeln("NYX ERROR: BootInfo pointer is NULL!");
        goto Halt;
    }

    debug_writeln("NYX: BootInfo pointer is not NULL.");

    if (boot_info->magic != NYOS_BOOT_INFO_MAGIC)
    {
        debug_writeln("NYX ERROR: Invalid BootInfo magic!");
        goto Halt;
    }

    if (boot_info->version != NYOS_BOOT_INFO_VERSION)
    {
        debug_writeln("NYX ERROR: Invalid BootInfo version!");
        goto Halt;
    }

    if (boot_info->size < sizeof(struct nyos_boot_info))
    {
        debug_writeln("NYX ERROR: Invalid BootInfo size!");
        goto Halt;
    }

    if (boot_info->memory_map_address == 0 || boot_info->memory_map_entry_count == 0)
    {
        debug_writeln("NYX ERROR: Invalid memory map!");
        goto Halt;
    }

    const char* handoff_message;
    switch (boot_info->firmware_type)
    {
        case NYOS_FIRMWARE_BIOS:
            handoff_message = "NYX: BIOS handoff successful!";
            break;
        case NYOS_FIRMWARE_UEFI:
            handoff_message = "NYX: UEFI handoff successful!";
            break;
        default:
            debug_writeln("NYX ERROR: Invalid firmware type!");
            goto Halt;
    }

    debug_writeln("NYX: BootInfo validated successfully!");
    debug_writeln(handoff_message);

    gdt_init();
    debug_writeln("NYX: GDT and TSS Loaded");
    idt_init();
    debug_writeln("NYX: IDT installed.");

#ifdef NYX_TEST_INVALID_OPCODE
    __asm__ volatile("nyx_test_rip: ud2");
#elif defined(NYX_TEST_PAGE_FAULT)
    // Both boot paths leave the first address above 4 GiB unmapped.
    __asm__ volatile("nyx_test_rip: movb (%0), %%al"
                     : : "r"(UINT64_C(0x100000000)) : "rax", "memory");
#elif defined(NYX_TEST_STACK_SWITCH)
    __asm__ volatile("int $254\nnyx_test_rip:");
#elif defined(NYX_TEST_UNEXPECTED_INTERRUPT)
    // A software interrupt saves the address immediately after INT.
    __asm__ volatile("int $255\nnyx_test_rip:");
#endif

Halt:
    cpu_halt_forever();
}
