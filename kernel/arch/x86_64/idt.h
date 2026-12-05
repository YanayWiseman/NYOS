#ifndef NYX_X86_64_IDT_H
#define NYX_X86_64_IDT_H

// Install the Interrupt Descriptor Table (IDT) after gdt_init has loaded our selectors.
void idt_init(void);

#endif
