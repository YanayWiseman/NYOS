#ifndef NYX_GDT_H
#define NYX_GDT_H

// The Global Descriptor Table (GDT) starts with an empty slot at offset 0.
// Each slot is 8 bytes. CS uses KERNEL_CODE and SS uses KERNEL_DATA.
// Ring 0 selectors are byte offsets in the GDT. The TSS occupies two slots.
enum
{
    KERNEL_CODE = 0x08,
    KERNEL_DATA = 0x10,
    KERNEL_TSS = 0x18,
    // Interrupt Stack Table slot number in the TSS. Slot 1 is ist[0].
    DOUBLE_FAULT_IST = 1
};

// Load our GDT and Task State Segment (TSS) before setting up the IDT.
void gdt_init(void);

#ifdef NYX_TEST_STACK_SWITCH
int on_double_fault_stack(const void* address);
#endif

#endif
