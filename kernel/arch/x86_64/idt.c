#include <stdint.h>

#include "cpu.h"
#include "gdt.h"
#include "idt.h"
#include "../../debug.h"

enum
{
    IDT_ENTRY_COUNT = 256,
    BREAKPOINT_VECTOR = 3,
    PAGE_FAULT_VECTOR = 14,
    // 0x8E marks a present ring 0 interrupt gate. Entry clears the interrupt flag.
    PRESENT_KERNEL_INTERRUPT_GATE = 0x8E
};

/*
 * The CPU uses the vector number as an index into the IDT.
 * Each 16-byte gate contains the address of an assembly entry point.
 * x86-64 splits that address across three fields in the gate.
 */
struct idt_gate
{
    uint16_t offset_low;  // Handler address bits 0-15.
    uint16_t code_selector;  // Selects the kernel code segment in our GDT.
    uint8_t ist;  // Zero uses normal stack selection. Values 1-7 select a TSS stack.
    uint8_t attributes;
    uint16_t offset_middle;  // Handler address bits 16-31.
    uint32_t offset_high;  // Handler address bits 32-63.
    uint32_t reserved;
};

// LIDT expects the last valid byte offset followed immediately by the table address.
struct __attribute__((packed)) idt_pointer
{
    uint16_t limit;
    uint64_t base;
};

_Static_assert(sizeof(struct idt_gate) == 16, "x86-64 IDT gate must be 16 bytes");
_Static_assert(sizeof(struct idt_pointer) == 10, "x86-64 LIDT operand must be 10 bytes");

static _Alignas(16) struct idt_gate idt[IDT_ENTRY_COUNT];

// exception_stubs.asm exports one entry address per vector in ascending order.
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

    // A double fault can happen while the CPU tries to deliver another fault.
    // Use IST1 so entry can succeed even if the current stack is unusable.
    idt[8].ist = DOUBLE_FAULT_IST;
#ifdef NYX_TEST_STACK_SWITCH
    // Exercise the same stack switch with INT 254 in the test build.
    idt[254].ist = idt[8].ist;
#endif

    const struct idt_pointer pointer =
    {
        .limit = sizeof(idt) - 1,
        .base = (uintptr_t)idt
    };
    // Load the location and size. The CPU reads the gates from the static array.
    __asm__ volatile("lidt %0" : : "m"(pointer) : "memory");
}

// The CPU reserves vectors 0-31. Higher vectors have no device handlers yet.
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
    {
        return "Unexpected interrupt";
    }

    return names[vector] ? names[vector] : "Reserved vector";
}

static void write_vector(unsigned int vector)
{
    char buffer[4]; // Up to 255, plus the string terminator.
    // Division gives us the last decimal digit first, so fill the buffer backwards.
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
    // Four bits make one hex digit. Print all 16 digits of the 64-bit value.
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

// its pretty self explanatory
static void write_page_fault_reason(uint64_t error_code)
{
    // Privilege: Bit 2 (U/S)
    debug_write((error_code & (1ULL << 2)) ? "user " : "kernel ");

    // Access type: Bit 4 (I/D) or Bit 1 (W/R)
    if (error_code & (1ULL << 4))
    {
        debug_write("instruction fetch, ");
    }
    else if (error_code & (1ULL << 1))
    {
        debug_write("write, ");
    }
    else
    {
        debug_write("read, ");
    }

    // Cause: Bit 0 (P) and Bit 3 (RSVD)
    if (error_code & (1ULL << 3))
    {
        debug_write("reserved bit set");

    }
    else if (error_code & (1ULL << 0))
    {
        debug_write("protection violation");

    }
    else
    {
        debug_write("page not present");

    }
}

/*
 * The assembly stub passes the saved instruction pointer (RIP) and, when
 * the CPU pushed an error code, a pointer to that code. Zero is a valid
 * error code, so we check the pointer before reading the value.
 * For a page fault, CR2 holds the virtual address the CPU tried to access.
 * All entries currently report the event and halt.
 */
void exception_handler(struct exception_frame* frame)
{
#ifdef NYX_TEST_STACK_SWITCH
    if (vector == 254 && on_double_fault_stack(&rip))
        debug_write("NYX: IST1 stack confirmed.\r\n");
#endif

    if (frame->vector == BREAKPOINT_VECTOR)
    {
        debug_write("NYX: Breakpoint (vector 3), RIP=");
        write_hex(frame->rip);
        debug_write("\r\n");
        return; // Return to assembly stub -> restore registers -> iretq
    }

    debug_write("NYX: ");
    debug_write(vector_name((unsigned int)frame->vector));
    debug_write(" (vector ");
    write_vector((unsigned int)frame->vector);
    debug_write("), RIP=");
    write_hex(frame->rip);

    if (frame->has_error_code)
    {
        debug_write(", error=");
        write_hex(frame->error_code);
    }

    if (frame->vector == PAGE_FAULT_VECTOR)
    {
        uint64_t cr2;
        __asm__ volatile("mov %%cr2, %0" : "=r"(cr2));
        debug_write(", CR2=");
        write_hex(cr2);
        if (frame->has_error_code)
        {
            debug_write(" (");
            write_page_fault_reason(frame->error_code);
            debug_write(")");
        }
    }
    debug_write("\r\n");
    cpu_halt_forever();
}
