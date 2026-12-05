# NYOS boot and IDT tests

Run these commands from the NYOS repository root. Both scripts test BIOS and UEFI in QEMU. A passing run reports `PASS BIOS` and `PASS UEFI` for each case. Failures show the captured debug log automatically.

## Bootloader test

Run `./test/bootloader-test` to check that both bootloaders reach NYX and hand it valid boot information.

| Flag | What it does |
| --- | --- |
| `-h`, `--help` | Show usage and exit. |
| `--log` | Show the captured debug log on successful boots. |

## IDT test

Run `./test/idt-test` to check IDT installation and run all four probes. Select at most one probe flag per run. You can combine `--log` with any probe.

| Flag | What it does |
| --- | --- |
| `-h`, `--help` | Show usage and exit. |
| `--log` | Show the captured debug log on successful boots. |
| `--stack-switch` | Use test vector 254 to confirm the CPU switches to the emergency stack (IST1). |
| `--invalid-opcode` | Trigger vector 6 and verify the saved instruction address (RIP). |
| `--page-fault` | Trigger vector 14 and verify RIP, the error code, and the faulting address (CR2). |
| `--unexpected-interrupt` | Trigger software interrupt 255 and verify the reported vector and return address. |

To inspect the logs from a successful page fault probe, run:

```bash
./test/idt-test --page-fault --log
```
