#ifndef NYOS_BOOT_INFO_H
#define NYOS_BOOT_INFO_H

/*
 * Shared boot protocol between the NYOS BIOS and UEFI bootloaders
 * and the NYOS kernel.
 *
 * Version 1 contract:
 * - The kernel is entered in x86-64 long mode with paging enabled.
 * - The first argument (RDI) is a pointer to this structure.
 * - The structure and memory map are accessible through the current
 *   address space. V1 uses identity mapping for these boot time objects.
 * - Address fields below are physical addresses, except
 *   kernel_virtual_base. With V1 identity mapping, physical and virtual
 *   addresses are equal for the kernel image.
 *
 * Do not change this layout without incrementing NYOS_BOOT_INFO_VERSION.
 */



#endif NTOS_BOOT_INFO_H