#ifndef NYX_GDT_H
#define NYX_GDT_H

// Ring 0 selectors are byte offsets in the GDT. The TSS occupies two slots.
enum
{
    KERNEL_CODE = 0x08,
    KERNEL_DATA = 0x10,
    KERNEL_TSS = 0x18,
    DOUBLE_FAULT_IST = 1
};

void gdt_init(void);

#ifdef NYX_TEST_STACK_SWITCH
int on_double_fault_stack(const void* address);
#endif

#endif
