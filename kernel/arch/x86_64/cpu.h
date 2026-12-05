#ifndef NYOS_X86_64_CPU_H
#define NYOS_X86_64_CPU_H

static inline _Noreturn void cpu_halt_forever(void)
{
    for (;;)
    {
        __asm__ volatile("cli; hlt" : : : "memory");
    }
}

#endif
