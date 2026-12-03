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
    uint64_t attributes;  // Extra hardware flags copied directly from the firmware, such as UEFI memory caching attributes or extended E820 attributes from BIOS.
};

// Tell the NYOS kernel the exact byte order of colors for every pixel in the screen's framebuffer memory.
enum nyos_framebuffer_pixel_format
{
    NYOS_FRAMEBUFFER_PIXEL_FORMAT_UNKNOWN,  // The pixel layout could not be determined or is unsupported, signaling the NYOS kernel not to draw using standard assumptions.
    NYOS_FRAMEBUFFER_PIXEL_FORMAT_RGBX8,  // Each 32 bit pixel stores Red in byte 0, Green in byte 1, Blue in byte 2, and 1 unused padding byte in byte 3. 
    NYOS_FRAMEBUFFER_PIXEL_FORMAT_BGRX8,  // Byte 0 is Blue, byte 1 is Green, byte 2 is Red, and byte 3 is unused padding, common in UEFI GOP
    NYOS_FRAMEBUFFER_PIXEL_FORMAT_BITMASK  // The hardware uses custom bit positions for Red, Green, and Blue
};

/*
 * Struct to give the NYOS kernel everything it needs to draw pixels directly onto the monitor after UEFI GOP shuts down.
 * pitch is the number of bytes between the starts of adjacent scanlines.
 */
struct nyos_framebuffer_info
{
    uint64_t address;
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
    uint32_t pixel_format;
};

/*
 * This strcut is passed to the NYOS kernel in RDI!!!
 *
 * memory_map_address points to an array of nyos_memory_map_entry.
 * kernel_physical_base/kernel_virtual_base identify the lowest loaded
 * address of the kernel image. kernel_size is the span from the lowest
 * loaded address to the highest loaded end address, including any gaps.
 *
 * A zero initramfs_address and initramfs_size mean no initramfs is present.
 * A zero framebuffer.address means no framebuffer is provided.
 */
struct nyos_boot_info
{
    uint64_t magic;
    uint32_t version;
    uint32_t size;

    uint32_t firmware_type;
    uint32_t flags;

    uint64_t memory_map_address;
    uint64_t memory_map_entry_count;

    uint64_t kernel_physical_base;
    uint64_t kernel_virtual_base;
    uint64_t kernel_size;

    uint64_t initramfs_address;
    uint64_t initramfs_size;

    struct nyos_framebuffer_info framebuffer;
};

/* Compile time checks: all bootloaders and the NYOS kernel must agree. */
#if defined(__cplusplus)
#define NYOS_STATIC_ASSERT(condition, message) static_assert(condition, message)
#else
#define NYOS_STATIC_ASSERT(condition, message) _Static_assert(condition, message)
#endif

NYOS_STATIC_ASSERT(sizeof(struct nyos_memory_map_entry) == 32, "nyos_memory_map_entry ABI size changed");
NYOS_STATIC_ASSERT(sizeof(struct nyos_framebuffer_info) == 24, "nyos_framebuffer_info ABI size changed");
NYOS_STATIC_ASSERT(offsetof(struct nyos_boot_info, memory_map_address) == 24, "nyos_boot_info memory map offset changed");
NYOS_STATIC_ASSERT(offsetof(struct nyos_boot_info, framebuffer) == 80, "nyos_boot_info framebuffer offset changed");
NYOS_STATIC_ASSERT(sizeof(struct nyos_boot_info) == 104, "nyos_boot_info ABI size changed");

#undef NYOS_STATIC_ASSERT

#ifdef __cplusplus
}
#endif

#endif