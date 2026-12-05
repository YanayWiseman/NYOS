#ifndef NYOS_X86_64_IO_H
#define NYOS_X86_64_IO_H

#include <stdint.h>

/*
 * x86 has a separate address space for I/O ports. INB and OUTB transfer
 * one byte between a port and AL, the low 8 bits of the RAX register.
 * The "Nd" constraint lets GCC use a small constant port number directly
 * or put the port number in DX. Volatile keeps the I/O operation observable.
 */
// Read one byte. "=a" tells GCC to take the result from AL.
static inline uint8_t inb(uint16_t port)
{
    uint8_t value;
    __asm__ volatile("inb %w1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

// Write one byte. "a" puts value in AL before OUTB runs.
static inline void outb(uint16_t port, uint8_t value)
{
    __asm__ volatile("outb %0, %w1" : : "a"(value), "Nd"(port));
}

#endif
