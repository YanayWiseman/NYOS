#ifndef NYOS_X86_64_CPU_H
#define NYOS_X86_64_CPU_H

// CLI disables maskable interrupts and HLT stops instruction execution.
// A non-maskable event can wake the CPU, so we repeat if execution resumes.
static inline _Noreturn void cpu_halt_forever(void)
{
    for (;;)
    {
        __asm__ volatile("cli; hlt" : : : "memory");
    }
}

#endif
