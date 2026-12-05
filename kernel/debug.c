#include "debug.h"
#include "arch/x86_64/io.h"

// The test runner connects QEMU's debug console to I/O port 0xE9.
// Each byte we write there appears in the captured boot log.
enum { QEMU_DEBUG_PORT = 0xE9 };

void debug_write(const char* message)
{
    // Stop at the zero byte that ends the C string, leaving it out of the log.
    while (*message != '\0')
    {
        outb(QEMU_DEBUG_PORT, (uint8_t)*message);
        ++message;
    }
}

void debug_writeln(const char* message)
{
    // Reuse the same output path and finish the line with carriage return (\r) and newline (\n).
    debug_write(message);
    debug_write("\r\n");
}
