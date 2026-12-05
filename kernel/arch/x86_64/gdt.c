#include <stddef.h>
#include <stdint.h>

#include "gdt.h"

/*
 * The CPU reads the 64-bit TSS at fixed byte offsets. Keep the reserved
 * fields and pack the structure so the compiler cannot insert padding.
 * The size and offset checks below catch changes to this hardware layout.
 */
struct __attribute__((packed)) task_state
{
    uint32_t reserved0;
    // Stack pointers for transitions to privilege levels 0, 1 and 2. Unused for now.
    uint64_t rsp[3];
    uint64_t reserved1;
    // An IDT gate can select one of these stacks even without a privilege change.
    uint64_t ist[7];
    uint64_t reserved2;
    uint16_t reserved3;
    uint16_t io_map_base;
};

// LGDT reads a 2-byte limit (last valid byte offset) followed by the 8-byte table address.
struct __attribute__((packed)) gdt_pointer
{
    uint16_t limit;
    uint64_t base;
};

_Static_assert(sizeof(struct task_state) == 104, "Invalid TSS size");
_Static_assert(offsetof(struct task_state, ist) == 36, "Invalid IST offset");
_Static_assert(sizeof(struct gdt_pointer) == 10, "Invalid GDTR operand");

// Reserve 16 KiB for double faults. Static storage keeps the stack, TSS and
// GDT available to the CPU after gdt_init returns.
static _Alignas(16) unsigned char double_fault_stack[16384];
static struct task_state tss;
static _Alignas(16) uint64_t gdt[5];

void gdt_init(void)
{
    // The stack grows down. Its initial pointer is just past the last byte.
    tss.ist[DOUBLE_FAULT_IST - 1] =
        (uintptr_t)(double_fault_stack + sizeof(double_fault_stack));
    tss.io_map_base = sizeof(tss); // No I/O bitmap within the TSS limit.

    // Divide the selector by the slot size to get the array index. Slot 0 stays zero.
    gdt[KERNEL_CODE / 8] = 0x00AF9A000000FFFFULL; // Present, readable 64-bit code.
    gdt[KERNEL_DATA / 8] = 0x00CF92000000FFFFULL; // Present, writable data.

    // Available 64-bit TSS (0x89). Its base spans both descriptor slots.
    // The low slot holds the limit and base bits 0-23 and 24-31 in separate
    // fields. The next slot holds base bits 32-63. LTR marks the descriptor busy.
    uint64_t base = (uintptr_t)&tss;
    gdt[KERNEL_TSS / 8] = (sizeof(tss) - 1) | ((base & 0xFFFFFF) << 16)
                        | (0x89ULL << 40) | (((base >> 24) & 0xFF) << 56);
    gdt[KERNEL_TSS / 8 + 1] = base >> 32;

    const struct gdt_pointer pointer = {sizeof(gdt) - 1, (uintptr_t)gdt};
    // LGDT changes the table address. We must also reload the segment registers
    // because the CPU caches descriptor information when it loads a selector.
    // A far return reloads CS and resumes at label 1 on the original stack.
    __asm__ volatile(
        "lgdt %[table]\n\t"
        "pushq %[code]\n\t"
        "leaq 1f(%%rip), %%rax\n\t"
        "pushq %%rax\n\t"
        "lretq\n"
        "1:\n\t"
        "mov %[data], %%ax\n\t"
        "mov %%ax, %%ss\n\t"
        "mov %%ax, %%ds\n\t"
        "mov %%ax, %%es\n\t"
        "mov %%ax, %%fs\n\t"
        "mov %%ax, %%gs\n\t"
        // Load the task register so the CPU can find the stack pointers in our TSS.
        "mov %[task], %%ax\n\t"
        "ltr %%ax"
        : : [table] "m"(pointer), [code] "i"(KERNEL_CODE),
            [data] "i"(KERNEL_DATA), [task] "i"(KERNEL_TSS)
        : "rax", "memory");
}

#ifdef NYX_TEST_STACK_SWITCH
// Check whether a handler-local address lies inside the reserved stack buffer.
int on_double_fault_stack(const void* address)
{
    return (uintptr_t)address >= (uintptr_t)double_fault_stack &&
           (uintptr_t)address < (uintptr_t)(double_fault_stack + sizeof(double_fault_stack));
}
#endif
