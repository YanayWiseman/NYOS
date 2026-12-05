#include "debug.h"
#include "arch/x86_64/io.h"

enum { QEMU_DEBUG_PORT = 0xE9 };

void debug_write(const char* message)
{
    while (*message != '\0')
    {
        outb(QEMU_DEBUG_PORT, (uint8_t)*message);
        ++message;
    }
}

void debug_writeln(const char* message)
{
    debug_write(message);
    debug_write("\r\n");
}
