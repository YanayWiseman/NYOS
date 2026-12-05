#ifndef NYOS_KERNEL_DEBUG_H
#define NYOS_KERNEL_DEBUG_H

// Write part of a line to the QEMU debug console. Later calls can add to it.
void debug_write(const char* message);

// Write a complete line. Pass the message without a trailing newline.
void debug_writeln(const char* message);

#endif
