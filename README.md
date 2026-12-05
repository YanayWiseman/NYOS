# NYOS

NYOS is an x86-64 operating system in development. Its kernel, **NYX**, is written in freestanding C and NASM assembly. Two custom bootloaders, one for BIOS and one for UEFI, load the same `kernel.elf` and jump to `kernel_main`.

On a normal boot, NYX checks the boot information, sets up the CPU's segment and exception tables, prints progress to QEMU's debug console, then halts. The last normal startup message is `NYX: IDT installed.` There is no interactive shell yet.

## Requirements

Run the commands from the repository root in Bash on x86-64 Linux. On Ubuntu, install the build tools, GNU-EFI, QEMU and OVMF (UEFI firmware for QEMU).

```bash
sudo apt update
sudo apt install gcc gcc-multilib binutils nasm python3 gnu-efi qemu-system-x86 ovmf
```

The BIOS loader needs GCC's 32-bit support. The UEFI build expects headers under `/usr/include/efi` and GNU-EFI libraries, startup object and linker script under `/usr/lib`. The QEMU commands use `/usr/share/OVMF/OVMF_CODE_4M.fd` with the matching variable-store template included in `boot/uefi/`.

## Quick start and tests

These commands compile from source, boot both firmware paths and close QEMU automatically. Each test uses a temporary build directory.

```bash
./test/bootloader-test --log
./test/idt-test
```

- `bootloader-test` checks that both bootloaders reach NYX and pass valid boot information.
- `idt-test` checks installation of the interrupt descriptor table (IDT), then runs four probes. Each probe checks the saved instruction address against the compiled kernel.

Look for **PASS BIOS** and **PASS UEFI** for each case. Failures show the captured logs and return a nonzero exit status. Add `--log` to see logs on success. For a headless run, prefix either command with `env -u DISPLAY -u WAYLAND_DISPLAY`.

To run a single probe, choose one of `--stack-switch`, `--invalid-opcode`, `--page-fault` or `--unexpected-interrupt`. To see a page fault in the log, run this command.

```bash
./test/idt-test --page-fault --log
```

The stack-switch probe uses vector 254 to check the emergency stack assigned to double faults. See [the test guide](test/doc.md) for all flags and expected behavior.

## Compile, link and package the boot images

For a manual QEMU session, use the same [build helpers](test/boot_test_support.py) as the tests. Run the blocks below in order in the **same terminal**. The first block creates a fresh directory for the outputs. Build the kernel first, then choose either or both bootloaders.

### 1. Compile and link NYX

```bash
mkdir -p build
export NYOS_BUILD="$(mktemp -d "$PWD/build/nyx.XXXXXX")"
PYTHONPATH=test python3 - <<'PY'
import os
from pathlib import Path
from boot_test_support import build_kernel

print(build_kernel(Path(os.environ["NYOS_BUILD"])))
PY
```

GCC compiles `kernel.c`, `debug.c`, `gdt.c` and `idt.c` without a host runtime. NASM assembles `exception_stubs.asm` as a 64-bit object. GNU `ld` links the objects using [kernel/kernel.ld](kernel/kernel.ld), which sets the image base to 2 MiB, selects `kernel_main` as the entry point and separates executable code from writable data.

The result is `$NYOS_BUILD/kernel.elf`. **Each bootloader is linked separately.** Packaging puts the kernel where the loader expects to find it at boot.

### 2. Build the BIOS disk image

```bash
PYTHONPATH=test python3 - <<'PY'
import os
from pathlib import Path
from boot_test_support import build_bios

out = Path(os.environ["NYOS_BUILD"])
print(build_bios(out, out / "kernel.elf"))
PY
```

NASM produces a 512-byte boot sector and a 32-bit stage 2 object. GCC compiles `loader.c` and `memory.c` with `-m32`. GNU `ld` links stage 2 using [stage2.ld](boot/bios/stage2.ld), and `objcopy` converts it to a flat binary.

The builder writes `nyos-bios.img` with the boot sector first, then 32 sectors for stage 2 and 64 for the kernel payload. The payload starts with a four-byte little-endian ELF length. This leaves **32,764 bytes** for the kernel file.

### 3. Build the UEFI application and boot directory

```bash
PYTHONPATH=test python3 - <<'PY'
import os
from pathlib import Path
from boot_test_support import build_uefi

out = Path(os.environ["NYOS_BUILD"])
print(build_uefi(out, out / "kernel.elf"))
PY
```

GCC compiles `efi_main.c`. GNU `ld` links it with the GNU-EFI startup object, libraries and linker script. `objcopy` converts the result into an x86-64 EFI application. The boot files have this layout.

```text
$NYOS_BUILD/
├── esp/
│   ├── EFI/BOOT/BOOTX64.EFI
│   └── kernel.elf
└── vars.fd
```

QEMU exposes `esp/` as a FAT volume. OVMF starts `BOOTX64.EFI`, which reads `kernel.elf` from the volume root. `vars.fd` is a writable copy of the firmware settings. For a rebuild, start at step 1 to get a fresh directory and repackage the new kernel.

## Run either bootloader manually

Run one command at a time after building its image. Both commands send debug port `0xE9` to the terminal. After `NYX: IDT installed.`, the CPU halts and QEMU stays open. Press **Ctrl+C** to exit.

### BIOS (SeaBIOS)

```bash
qemu-system-x86_64 -machine pc -m 512M -boot c \
  -drive "if=ide,format=raw,file=$NYOS_BUILD/nyos-bios.img" \
  -display none -serial none -monitor none -no-reboot \
  -debugcon stdio -global isa-debugcon.iobase=0xe9
```

### UEFI (OVMF)

```bash
TMPDIR="$NYOS_BUILD" qemu-system-x86_64 -machine q35 -m 512M \
  -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd \
  -drive "if=pflash,format=raw,file=$NYOS_BUILD/vars.fd" \
  -drive "format=raw,file=fat:rw:$NYOS_BUILD/esp" \
  -display none -serial none -monitor none -no-reboot \
  -debugcon stdio -global isa-debugcon.iobase=0xe9
```

## Follow the code

| Location | Role |
| --- | --- |
| [boot/bios](boot/bios/) and [boot/uefi](boot/uefi/) | Prepare memory, load the ELF and hand control to NYX in 64-bit mode. |
| [nyos_boot_info.h](boot/include/nyos/nyos_boot_info.h) | Defines the shared boot information and memory map. Both loaders pass a pointer in `RDI`. |
| [kernel/kernel.c](kernel/kernel.c) | Validates the handoff, initializes the CPU tables and runs a probe when selected by a test build. |
| [kernel/debug.c](kernel/debug.c) | Writes text to QEMU. `debug_write` lets several calls share a line and `debug_writeln` finishes the line. |
| [kernel/arch/x86_64](kernel/arch/x86_64/) | Contains CPU and port I/O helpers, the global descriptor table (GDT), task state segment (TSS), IDT and assembly entry stubs. |

The IDT has 256 entries. The current handler reports the vector, saved instruction address and any CPU error code, then halts. Page faults also report the address accessed. Double faults use a dedicated stack configured through the TSS. Maskable hardware interrupts are still disabled.
