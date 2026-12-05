#include <stdint.h>

#include "cpu.h"
#include "gdt.h"
#include "idt.h"
#include "../../debug.h"

enum
{
    IDT_ENTRY_COUNT = 256,
    PAGE_FAULT_VECTOR = 14,
    PRESENT_KERNEL_INTERRUPT_GATE = 0x8E
};

struct idt_gate
{
    uint16_t offset_low;
    uint16_t code_selector;
    uint8_t ist;
    uint8_t attributes;
    uint16_t offset_middle;
    uint32_t offset_high;
    uint32_t reserved;
};

struct __attribute__((packed)) idt_pointer
{
    uint16_t limit;
    uint64_t base;
};

_Static_assert(sizeof(struct idt_gate) == 16, "x86-64 IDT gate must be 16 bytes");
_Static_assert(sizeof(struct idt_pointer) == 10, "x86-64 LIDT operand must be 10 bytes");

static _Alignas(16) struct idt_gate idt[IDT_ENTRY_COUNT];

extern void (*const vector_stubs[IDT_ENTRY_COUNT])(void);

void idt_init(void)
{
    for (unsigned int vector = 0; vector < IDT_ENTRY_COUNT; ++vector)
    {
        uintptr_t handler = (uintptr_t)vector_stubs[vector];
        idt[vector] = (struct idt_gate)
        {
            .offset_low = (uint16_t)handler,
            .code_selector = KERNEL_CODE,
            .attributes = PRESENT_KERNEL_INTERRUPT_GATE,
            .offset_middle = (uint16_t)(handler >> 16),
            .offset_high = (uint32_t)(handler >> 32)
        };
    }

    idt[8].ist = DOUBLE_FAULT_IST;
#ifdef NYX_TEST_STACK_SWITCH
    idt[254].ist = idt[8].ist;
#endif

    const struct idt_pointer pointer =
    {
        .limit = sizeof(idt) - 1,
        .base = (uintptr_t)idt
    };
    __asm__ volatile("lidt %0" : : "m"(pointer) : "memory");
}

static const char* vector_name(unsigned int vector)
{
    static const char* const names[32] =
    {
        [0] = "Divide error",
        [1] = "Debug",
        [2] = "Non-maskable interrupt",
        [3] = "Breakpoint",
        [4] = "Overflow",
        [5] = "Bound range exceeded",
        [6] = "Invalid opcode",
        [7] = "Device not available",
        [8] = "Double fault",
        [9] = "Legacy coprocessor segment overrun",
        [10] = "Invalid TSS",
        [11] = "Segment not present",
        [12] = "Stack segment fault",
        [13] = "General protection fault",
        [14] = "Page fault",
        [16] = "x87 floating-point exception",
        [17] = "Alignment check",
        [18] = "Machine check",
        [19] = "SIMD floating-point exception",
        [20] = "Virtualization exception",
        [21] = "Control protection exception",
        [28] = "Hypervisor injection exception",
        [29] = "VMM communication exception",
        [30] = "Security exception"
    };

    if (vector >= 32)
        return "Unexpected interrupt";
    return names[vector] ? names[vector] : "Reserved vector";
}

static void write_vector(unsigned int vector)
{
    char buffer[4]; // Up to 255, plus the string terminator.
    char* cursor = buffer + sizeof(buffer);
    *--cursor = '\0';
    do
    {
        *--cursor = '0' + vector % 10;
        vector /= 10;
    } while (vector);
    debug_write(cursor);
}

static void write_hex(uint64_t value)
{
    const char digits[] = "0123456789abcdef";
    char buffer[17];
    for (unsigned int digit = 0; digit < 16; ++digit)
    {
        buffer[15 - digit] = digits[value & 0xF];
        value >>= 4;
    }
    buffer[16] = '\0';
    debug_write("0x");
    debug_write(buffer);
}

_Noreturn void exception_handler(unsigned int vector, uint64_t rip,
                                 const uint64_t* error_code, uint64_t cr2)
{
#ifdef NYX_TEST_STACK_SWITCH
    if (vector == 254 && on_double_fault_stack(&rip))
        debug_write("NYX: IST1 stack confirmed.\r\n");
#endif
    debug_write("NYX: ");
    debug_write(vector_name(vector));
    debug_write(" (vector ");
    write_vector(vector);
    debug_write("), RIP=");
    write_hex(rip);
    if (error_code)
    {
        debug_write(", error=");
        write_hex(*error_code);
    }
    if (vector == PAGE_FAULT_VECTOR)
    {
        debug_write(", CR2=");
        write_hex(cr2);
    }
    debug_write("\r\n");
    cpu_halt_forever();
}
