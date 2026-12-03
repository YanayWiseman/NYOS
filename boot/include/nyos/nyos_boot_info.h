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

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus  // Check if this code is currently being processed by a cpp compiler
extern "C" {  // Tell the cpp compiler to disable name mangling for all declarations inside the block and use standard C calling conventions.
#endif


// Define the signature boot info value, it will be checked in order to make sure that the bootloaders passed in the right values in the right fields.
#define NYOS_BOOT_INFO_MAGIC  UINT64_C(0x544F4F42534F594E)  // This translates to "NYOSBOOT" (in little endian)

// Define the nyos boot info struct version, currently it is 1, we will maybe edit the nyos boot info struct and update this.
#define NYOS_BOOT_INFO_VERSION UINT32_C(1)

// Define the types of firmwares NYOS support and have implemented a bootloader for, currently it is UEFI and BIOS.

// We start counting from 1 because out bootloaders zero out structures in memory using memset(),
// this prevents a bug where the kernel recieves 0 as input where the boot info isn't valid and out kernel could still accep it.
enum nyos_firmware_type
{
    NYOS_FIRMWARE_BIOS = 1,
    NYOS_FIRMWARE_UEFI
};

// Define on/off switches that tell the kernel which optional features the bootloader successfully loaded and prepared.
enum nyos_boot_info_flags
{
    // Because each flag occupies its own bit, we cab combine and check them using bitwise operators
    NYOS_BOOT_INFO_FLAG_FRAMEBUFFER_VALID = UINT32_C(1) << 0,
    NYOS_BOOT_INFO_FLAG_INITRAMFS_VALID = UINT32_C(1) << 1
};

/*
 * Enum to help describe every chunk of phisycal RAM.
 *
 * USABLE:
 *   Available for general allocation by the kernel.
 * RESERVED:
 *   Must not be used by the kernel.
 * ACPI_RECLAIMABLE:
 *   ACPI data; reclaimable after the kernel has copied/processed it.
 * ACPI_NVS:
 *   ACPI non volatile sleep state memory; preserve it.
 * BAD:
 *   Known bad physical memory; never use it.
 * BOOTLOADER_RECLAIMABLE:
 *   Occupied by bootloader data that the kernel may reclaim after it has
 *   finished consuming the boot information and other bootloader data.
 * KERNEL_AND_MODULES:
 *   Occupied by the loaded kernel or boot modules; do not reclaim.
 */
enum nyos_memory_type
{
    NYOS_MEMORY_USABLE = 1,
    NYOS_MEMORY_RESERVED,
    NYOS_MEMORY_ACPI_RECLAIMABLE,
    NYOS_MEMORY_ACPI_NVS,
    NYOS_MEMORY_BAD,
    NYOS_MEMORY_BOOTLOADER_RECLAIMABLE,
    NYOS_MEMORY_KERNEL_AND_MODULES
};

/*
 * Describe one normalized physical memory range.
 * When a bootloader starts up, it asks the firmware for a list of all RAM regions in the system.
 * It converts that list into an array of nyos_memory_map_entry structs and passes the array's location and item count to the NYOS kernel.
 * 
 * base and length are byte quantities, not page counts.
 * attributes preserves the source firmware's attributes where available:
 * UEFI descriptor attributes are copied as-is; E820 attributes are
 * zero-extended. The meaning of those raw bits is firmware-specific.
 */
struct nyos_memory_map_entry
{
    uint64_t base;  // The starting physical memory address of this RAM region in bytes.
    uint64_t length;  // The size of this RAM region in bytes (not in 4 KB pages).
    uint32_t type;  // What this RAM is used for, using the values from enum nyos_memory_type.
    uint32_t reserved;  // Explicit 4 byte padding set to 0. Because attributes is an 8 byte uint64_t, the compiler would insert 4 bytes of hidden padding after type anyway to align so we might aswell have control of it if ykwim
    uint64_t attributes;
};

#ifdef __cplusplus
}
#endif

#endif