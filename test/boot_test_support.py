"""Shared NYOS image builders and QEMU runner."""

import os
from pathlib import Path
import shutil
import subprocess
import sys
import time


REPO_ROOT = Path(__file__).resolve().parents[1]
KERNEL_MARKERS = (
    "NYX: Kernel entry reached!",
    "NYX: BootInfo validated successfully!",
)
BOOT_TIMEOUT = 20


def run(*args):
    subprocess.run(args, check=True, cwd=REPO_ROOT)


def build_kernel(output, *, defines=()):
    objects = []
    flags = ["-ffreestanding", "-fno-pie", "-fno-stack-protector",
             "-mno-red-zone", "-mgeneral-regs-only"]
    flags.extend(f"-D{define}" for define in defines)
    for source in ("kernel", "debug", "arch/x86_64/gdt", "arch/x86_64/idt"):
        obj = output / (Path(source).name + ".o")
        run("gcc", *flags, "-c", f"kernel/{source}.c", "-o", obj)
        objects.append(obj)

    stubs = output / "exception_stubs.o"
    run("nasm", "-f", "elf64", "kernel/arch/x86_64/exception_stubs.asm", "-o", stubs)
    kernel = output / "kernel.elf"
    run("ld", "-nostdlib", "-T", "kernel/kernel.ld", "-o", kernel, *objects, stubs)
    return kernel


def build_bios(output, kernel):
    stage1 = output / "stage1.bin"
    stage2 = output / "stage2.bin"
    run("nasm", "-f", "bin", "boot/bios/stage1.asm", "-o", stage1)
    run("nasm", "-f", "elf32", "boot/bios/stage2.asm", "-o", output / "stage2.o")
    for source in ("loader", "memory"):
        run("gcc", "-m32", "-Os", "-ffreestanding", "-fno-pie",
            "-fno-stack-protector", "-c", f"boot/bios/{source}.c",
            "-o", output / f"{source}.o")
    run("ld", "-m", "elf_i386", "-nostdlib", "-T", "boot/bios/stage2.ld",
        "-o", output / "stage2.elf", output / "stage2.o", output / "loader.o",
        output / "memory.o")
    run("objcopy", "-O", "binary", output / "stage2.elf", stage2)

    # Stage 1 reads 32 sectors for stage 2, which reads 64 for the ELF payload.
    boot_sector = stage1.read_bytes()
    loader = stage2.read_bytes()
    elf = kernel.read_bytes()
    payload = len(elf).to_bytes(4, "little") + elf
    if len(boot_sector) != 512 or len(loader) > 32 * 512 or len(payload) > 64 * 512:
        raise ValueError("BIOS boot sector, stage 2, or ELF does not fit its disk slot")

    image = output / "nyos-bios.img"
    image.write_bytes(
        (boot_sector + loader.ljust(32 * 512, b"\0")
         + payload.ljust(64 * 512, b"\0")).ljust(1024 * 1024, b"\0")
    )
    return image


def build_uefi(output, kernel):
    esp = output / "esp"
    boot_dir = esp / "EFI" / "BOOT"
    boot_dir.mkdir(parents=True)
    run("gcc", "-I/usr/include/efi", "-I/usr/include/efi/x86_64",
        "-I/usr/include/efi/protocol", "-fpic", "-ffreestanding",
        "-fno-stack-protector", "-fshort-wchar", "-mno-red-zone",
        "-maccumulate-outgoing-args", "-fno-strict-aliasing",
        "-fno-merge-constants", "-c", "boot/uefi/efi_main.c",
        "-o", output / "efi_main.o")
    run("ld", "-nostdlib", "-znocombreloc", "-T", "/usr/lib/elf_x86_64_efi.lds",
        "-shared", "-Bsymbolic", "/usr/lib/crt0-efi-x86_64.o",
        output / "efi_main.o", "-L/usr/lib", "-lefi", "-lgnuefi",
        "-o", output / "bootloader.so")
    run("objcopy", "-j", ".text", "-j", ".sdata", "-j", ".data", "-j", ".rodata",
        "-j", ".dynamic", "-j", ".dynsym", "-j", ".rel", "-j", ".rela",
        "-j", ".reloc", "--output-target=efi-app-x86_64",
        output / "bootloader.so", boot_dir / "BOOTX64.EFI")
    shutil.copyfile(kernel, esp / "kernel.elf")
    shutil.copyfile(REPO_ROOT / "boot/uefi/OVMF_VARS_4M.fd", output / "vars.fd")
    return esp


def markers_in_order(log, markers):
    offset = 0
    for marker in markers:
        position = log.find(marker, offset)
        if position == -1:
            return False
        offset = position + len(marker)
    return True


def test_boot(name, output, qemu_args, markers, result, *, show_log):
    debug_log = output / f"{name.lower()}-debug.log"
    qemu_log = output / f"{name.lower()}-qemu.log"
    debug_log.touch()
    display_args = []
    if not (os.environ.get("DISPLAY") or os.environ.get("WAYLAND_DISPLAY")):
        display_args = ["-display", "none"]

    print(f"Starting {name} in QEMU...", flush=True)
    reason = f"expected boot messages did not appear within {BOOT_TIMEOUT}s"
    with qemu_log.open("wb") as diagnostics, subprocess.Popen(
        ["qemu-system-x86_64", "-m", "512M", "-no-reboot", "-no-shutdown",
         "-serial", "none", "-monitor", "none", "-debugcon", f"file:{debug_log}",
         "-global", "isa-debugcon.iobase=0xe9", *display_args, *qemu_args],
        stdout=diagnostics, stderr=subprocess.STDOUT,
        env={**os.environ, "TMPDIR": str(output)},
    ) as qemu:
        try:
            deadline = time.monotonic() + BOOT_TIMEOUT
            while time.monotonic() < deadline:
                log = debug_log.read_text(errors="replace")
                if "NYX ERROR:" in log:
                    reason = "kernel reported a BootInfo error"
                    break
                if markers_in_order(log, markers):
                    if show_log:
                        print(log, end="", flush=True)
                    print(f"PASS {name}: {result}", flush=True)
                    return True
                if qemu.poll() is not None:
                    reason = f"QEMU exited with status {qemu.returncode}"
                    break
                time.sleep(0.1)
        finally:
            if qemu.poll() is None:
                qemu.terminate()
                try:
                    qemu.wait(timeout=2)
                except subprocess.TimeoutExpired:
                    qemu.kill()

    print(f"FAIL {name}: {reason}", file=sys.stderr)
    print("Expected messages in this order:", *markers, sep="\n", file=sys.stderr)
    print("Debug log:", debug_log.read_text(errors="replace").rstrip() or "(empty)",
          sep="\n", file=sys.stderr)
    diagnostics = qemu_log.read_text(errors="replace").rstrip()
    if diagnostics:
        print("QEMU output:", diagnostics, sep="\n", file=sys.stderr)
    return False


def run_firmware_tests(output, kernel, *, result, extra_markers=(), show_log=False):
    bios_image = build_bios(output, kernel)
    esp = build_uefi(output, kernel)

    bios_passed = test_boot(
        "BIOS", output,
        ["-machine", "pc", "-boot", "c", "-drive", f"if=ide,format=raw,file={bios_image}"],
        ("NYOS BootInfo ready; entries:", "Jumping to kernel with RDI=BootInfo",
         *KERNEL_MARKERS, "NYX: BIOS handoff successful!", *extra_markers),
        result,
        show_log=show_log,
    )
    uefi_passed = test_boot(
        "UEFI", output,
        ["-machine", "q35",
         "-drive", "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd",
         "-drive", f"if=pflash,format=raw,file={output / 'vars.fd'}",
         "-drive", f"format=raw,file=fat:rw:{esp}"],
        ("UEFI: Boot Services exited!", "UEFI: Jumping to kernel!",
         *KERNEL_MARKERS, "NYX: UEFI handoff successful!", *extra_markers),
        result,
        show_log=show_log,
    )
    return bios_passed and uefi_passed
