/*
 * Both NYOS bootloaders jump to kernel_main in 64-bit mode with paging on.
 * They set up a stack and put the address of nyos_boot_info in RDI. Our C
 * calling convention uses RDI for the first argument, so we get boot_info
 * directly. The loader has already mapped the structure and its memory map.
 *
 * Code that depends on the CPU architecture lives under arch/. NYX currently
 * targets x86_64, so that is where we set up the CPU's descriptor tables.
 */
#include "../boot/include/nyos/nyos_boot_info.h"
#include "arch/x86_64/cpu.h"
#include "arch/x86_64/idt.h"
#include "arch/x86_64/gdt.h"
#include "debug.h"

// The loader jumps here. There is no caller to return to when setup finishes.
_Noreturn void kernel_main(const struct nyos_boot_info* boot_info)
{
    debug_writeln("NYX: Kernel entry reached!");

    // Check the pointer before reading any fields through it.
    if (boot_info == 0)
    {
        debug_writeln("NYX ERROR: BootInfo pointer is NULL!");
        goto Halt;
    }

    debug_writeln("NYX: BootInfo pointer is not NULL.");

    // Look for the NYOSBOOT signature, then check that we understand the
    // layout and that all the fields our version expects fit in the buffer.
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

    // Check that the loader supplied a map. We have yet to inspect the individual ranges.
    if (boot_info->memory_map_address == 0 || boot_info->memory_map_entry_count == 0)
    {
        debug_writeln("NYX ERROR: Invalid memory map!");
        goto Halt;
    }

    // Both loaders run this same kernel. The firmware field tells us which one got us here.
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

    // Install our segments and emergency stack first. The IDT entries refer
    // to the code selector in the GDT and the stack slot in the TSS.
    gdt_init();
    debug_writeln("NYX: GDT and TSS Loaded");
    idt_init();
    debug_writeln("NYX: IDT installed.");

    // idt-test builds one probe at a time and looks up nyx_test_rip in the ELF.
    // For a fault the CPU saves the address of the failing instruction.
    // For INT it saves the next address, so the label goes after INT.
#ifdef NYX_TEST_INVALID_OPCODE
    // UD2 deliberately raises an invalid opcode exception (vector 6).
    __asm__ volatile("nyx_test_rip: ud2");
#elif defined(NYX_TEST_PAGE_FAULT)
    // Both boot paths leave the first address above 4 GiB unmapped.
    __asm__ volatile("nyx_test_rip: movb (%0), %%al" : : "r"(UINT64_C(0x100000000)) : "rax", "memory");
#elif defined(NYX_TEST_STACK_SWITCH)
    // This test gate uses the same emergency stack as the double-fault gate.
    __asm__ volatile("int $254\nnyx_test_rip:");
#elif defined(NYX_TEST_UNEXPECTED_INTERRUPT)
    // A software interrupt saves the address immediately after INT.
    __asm__ volatile("int $255\nnyx_test_rip:");
#elif defined(NYX_TEST_DIVIDE_ERROR)
    uint64_t zero = 0;
    __asm__ volatile(
        "xor %%edx, %%edx\n\t"
        "mov $1, %%eax\n\t"
        "nyx_test_rip:\n\t"
        "div %[divisor]"
        :
        : [divisor] "r"(zero)
        : "rax", "rdx");
#elif defined(NYX_TEST_BREAKPOINT)
    uint64_t r12_val = 0x1111222233334444ULL;
    uint64_t r13_val = 0x5555666677778888ULL;
    uint64_t r14_val = 0x9999AAAABBBBCCCCULL;
    uint64_t r15_val = 0xDDDDEEEEFFFF0000ULL;
    uint64_t rbx_val = 0x123456789ABCDEF0ULL;

    __asm__ volatile(
        "int3\n\t"
        "nyx_test_rip:"
        : "+b"(rbx_val), "+r"(r12_val), "+r"(r13_val), "+r"(r14_val), "+r"(r15_val)
        :
        : "memory");

    if (rbx_val == 0x123456789ABCDEF0ULL && r12_val == 0x1111222233334444ULL && r13_val == 0x5555666677778888ULL &&
        r14_val == 0x9999AAAABBBBCCCCULL && r15_val == 0xDDDDEEEEFFFF0000ULL)
    {
        debug_write("NYX: Breakpoint returned with registers intact.\r\n");
    }
    else
    {
        debug_write("NYX: Breakpoint register corruption!\r\n");
    }
#endif

    // Normal boot ends here for now. Failed handoff checks also stop here.
Halt:
    cpu_halt_forever();
}
