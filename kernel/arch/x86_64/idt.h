#ifndef NYX_X86_64_IDT_H
#define NYX_X86_64_IDT_H

#include <stdint.h>

struct exception_frame
{
    // Pushed by common_stub (in reverse order of push)
    uint64_t r15;
    uint64_t r14;
    uint64_t r13;
    uint64_t r12;
    uint64_t r11;
    uint64_t r10;
    uint64_t r9;
    uint64_t r8;
    uint64_t rdi;
    uint64_t rsi;
    uint64_t rbp;
    uint64_t rdx;
    uint64_t rcx;
    uint64_t rbx;
    uint64_t rax;

    // Pushed by VECTOR_STUB
    uint64_t vector;
    uint64_t has_error_code; // 1 if CPU pushed error_code, 0 if dummy
    uint64_t error_code;

    // Pushed automatically by the CPU on interrupt/exception
    uint64_t rip;
    uint64_t cs;
    uint64_t rflags;
    uint64_t rsp;
    uint64_t ss;
};

// Install the Interrupt Descriptor Table (IDT) after gdt_init has loaded our selectors.
void idt_init(void);

#endif
