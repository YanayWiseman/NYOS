#include "../include/nyos/nyos_boot_info.h"
#include <stdint.h>
#include "limine.h"
#include "memory.h"

extern void bios_enter_long_mode(uint32_t pml4, uint64_t entry, uint64_t stack_top, uint32_t boot_info_address);
extern void bios_outb(uint16_t port, uint8_t value);
extern _Noreturn void bios_halt(void);

/*
	Prints a string.
	Input: String pointer.
	Output: None.
*/
static void debug_puts(const char *text)
{
    while (*text != '\0') 
    {
        bios_outb(0xE9, (uint8_t)*text++);
    }
}

/*
	Prints a hexadecimal number.
	Input: 64-bit unsigned integer.
	Output: None.
*/
static void debug_hex64(uint64_t value)
{
    static const char digits[] = "0123456789ABCDEF";

    debug_puts("0x");

    for (uint32_t i = 0; i < 16; ++i) 
    {
        bios_outb(0xE9, (uint8_t)digits[(uint32_t)(value >> 60)]);
        value <<= 4;
    }
}

/*
	Prints a decimal number.
	Input: 32-bit unsigned integer.
	Output: None.
*/
static void debug_dec(uint32_t value)
{
    char digits[10];
    uint32_t count = 0;

    do 
    {
        digits[count++] = (char)('0' + value % 10);
        value /= 10;
    } while (value != 0);

    while (count != 0) 
    {
        bios_outb(0xE9, (uint8_t)digits[--count]);
    }
}

static uint16_t read_le16(const uint8_t* p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_le32(const uint8_t* p)
{
    return (uint32_t)read_le16(p) | ((uint32_t)read_le16(p + 2) << 16);
}

static uint64_t read_le64(const uint8_t* p)
{
    return (uint64_t)read_le32(p) | ((uint64_t)read_le32(p + 4) << 32);
}



/*
    Loads a static x86-64 ELF.
    Input: File bytes, size, image output pointer.
    Output: Segment count, or zero on failure.
*/
static uint32_t elf64_load(const uint8_t* file, uint32_t size, struct elf64_image* image)
{
    enum 
    {
        EHDR_SIZE = 64, PHDR_SIZE = 56,
        PT_LOAD = 1, PT_DYNAMIC = 2, PT_INTERP = 3, PF_X = 1
    };

    /* The disk staging check already verified the ELF magic. */
    if (size < EHDR_SIZE ||
        file[4] != 2 || file[5] != 1 || file[6] != 1 ||
        read_le16(file + 16) != 2 ||  /* ET_EXEC */
        read_le16(file + 18) != 62 || /* EM_X86_64 */
        read_le32(file + 20) != 1 ||
        read_le16(file + 52) != EHDR_SIZE ||
        read_le16(file + 54) != PHDR_SIZE)
    {
        return 0;
    }

    uint64_t entry = read_le64(file + 24);
    uint64_t phoff = read_le64(file + 32);
    uint32_t count = read_le16(file + 56);

    /* Check the table bounds before reading any program headers. */
    if (count == 0 || phoff < EHDR_SIZE || phoff > size || count * PHDR_SIZE > size - (uint32_t)phoff)
    {
        return 0;
    }

    const uint8_t* ph = file + (uint32_t)phoff;
    uint32_t load_count = 0;
    bool entry_is_executable = false;
    uint64_t virtual_base = 0;
    uint64_t last_end = 0;

    for (uint32_t i = 0; i < count; ++i, ph += PHDR_SIZE)
    {
        uint32_t type = read_le32(ph);
        if (type == PT_DYNAMIC || type == PT_INTERP)
        {
            return 0;
        }
        if (type != PT_LOAD)
        {
            continue;
        }

        uint64_t offset = read_le64(ph + 8);
        uint64_t vaddr = read_le64(ph + 16);
        uint64_t paddr = read_le64(ph + 24);
        uint64_t filesz = read_le64(ph + 32);
        uint64_t memsz = read_le64(ph + 40);
        uint64_t align = read_le64(ph + 48);
        
        if (filesz > memsz || offset > size || filesz > size - offset || memsz > UINT64_MAX - vaddr || paddr != vaddr ||
            vaddr >= UINT64_C(0x100000000) || memsz > UINT64_C(0x100000000) - vaddr)
        {
            return 0;
        }
        if (memsz == 0)
        {
            continue;
        }
        if (align > 1 && ((align & (align - 1)) != 0 || ((vaddr ^ offset) & (align - 1)) != 0))
        {
            return 0;
        }
        if (load_count == 0)
        {
            virtual_base = vaddr & ~UINT64_C(0xFFF);
        }
        else if (vaddr < last_end)
        {
            return 0; /* Overlapping or out-of-order segments. */
        }
        last_end = vaddr + memsz;

        ++load_count;
        if ((read_le32(ph + 4) & PF_X) != 0 && entry >= vaddr && entry - vaddr < memsz)
        {
            entry_is_executable = true;
        }
    }

    if (!entry_is_executable)
    {
        return 0;
    }

    uint64_t span = last_end - virtual_base;
    if (span > UINT32_MAX - 4095u)
    {
        return 0;
    }

    uint32_t pages = ((uint32_t)span + 4095u) / 4096u;
    if (virtual_base > UINT32_MAX || !memory_alloc_pages_at((uint32_t)virtual_base, pages))
    {
        return 0;
    }

    uint32_t physical_base = (uint32_t)virtual_base;
    uint32_t image_size = pages * 4096u;
    uint8_t* target = (uint8_t*)(uintptr_t)physical_base;

    /* Clear the image so BSS and gaps start at zero. */
    for (uint32_t i = 0; i < image_size; ++i)
    {
        target[i] = 0;
    }

    /* The first pass already validated these headers and ranges. */
    ph = file + (uint32_t)phoff;
    for (uint32_t i = 0; i < count; ++i, ph += PHDR_SIZE)
    {
        if (read_le32(ph) != PT_LOAD)
        {
            continue;
        }

        uint32_t filesz = (uint32_t)read_le64(ph + 32);
        if (filesz == 0)
        {
            continue;
        }

        uint32_t offset = (uint32_t)read_le64(ph + 8);
        uint32_t delta = (uint32_t)(read_le64(ph + 16) - virtual_base);

        for (uint32_t j = 0; j < filesz; ++j)
        {
            target[delta + j] = file[offset + j];
        }
    }

    image->entry = entry;
    image->virtual_base = virtual_base;
    image->physical_base = physical_base;
    image->size = image_size;
    return load_count;
}

#define PAGE_SIZE    4096u
#define PAGE_MASK    UINT64_C(0xFFFFF000)  /* Physical pages below 4 GiB. */
#define PAGE_PRESENT UINT64_C(1)
#define PAGE_WRITE   UINT64_C(2)
#define PAGE_NX      (UINT64_C(1) << 63)

static uint32_t allocate_page_table(void)
{
    uint32_t address = memory_alloc_pages(1);
    if (address != 0)
    {
        uint64_t* table = (uint64_t*)(uintptr_t)address;
        for (uint32_t i = 0; i < 512; ++i)
        {
            table[i] = 0;
        }
    }

    return address;
}

/*
    Walks to a 4 KiB page entry.
    Input: PML4 address, virtual address, create flag.
    Output: Page entry pointer, or NULL on failure.
*/
static uint64_t* page_entry(uint32_t root, uint64_t address, bool create)
{
    /* Check that the address is canonical for four-level paging. */
    uint64_t high = address >> 47;
    if (high != 0 && high != 0x1FFFF)
    {
        return NULL;
    }

    uint64_t* table = (uint64_t*)(uintptr_t)root;
    for (uint32_t shift = 39; shift > 12; shift -= 9)
    {
        uint64_t* entry = &table[(address >> shift) & 0x1FF];
        if ((*entry & PAGE_PRESENT) == 0)
        {
            uint32_t next = create ? allocate_page_table() : 0;
            if (next == 0)
            {
                return NULL;
            }

            *entry = next | PAGE_PRESENT | PAGE_WRITE;
        }

        table = (uint64_t*)(uintptr_t)(*entry & PAGE_MASK);
    }

    return &table[(address >> 12) & 0x1FF];
}

bool bios_map_page(uint32_t root, uint64_t virt, uint32_t phys, uint64_t flags)
{
    uint64_t* slot = page_entry(root, virt, true);
    uint64_t entry = phys | flags | PAGE_PRESENT;

    if (slot == NULL || (*slot != 0 && *slot != entry))
    {
        return false;
    }

    *slot = entry;
    return true;
}

/*
    Identity-map a page-aligned physical range.
    Input: Page-table root, physical base, byte length, page flags.
    Output: True if every page was mapped successfully.
*/
static bool map_identity_range(uint32_t root, uint32_t base, uint32_t length, uint64_t flags)
{
    if (length == 0 || (base & 0xFFFu) != 0 || (length & 0xFFFu) != 0 || (uint64_t)base + length > UINT64_C(0x100000000))
    {
        return false;
    }

    for (uint64_t address = base; address < (uint64_t)base + length; address += PAGE_SIZE)
    {
        if (!bios_map_page(root, address, (uint32_t)address, flags))
        {
            return false;
        }
    }

    return true;
}

/*
    Builds the handoff page tables.
    Input: Validated ELF file and loaded image.
    Output: PML4 physical address, or zero on failure.
*/
static uint32_t build_page_tables(const uint8_t* file, const struct elf64_image* image, uint32_t boot_info_address, uint32_t memory_map_address, uint32_t memory_map_bytes, uint32_t stack_address, uint32_t stack_bytes)
{
    uint32_t root = allocate_page_table();
    if (root == 0)
    {
        return 0;
    }

    /* Identity-map low memory for stage 2, its stack, and VGA text. */
    for (uint32_t addr = PAGE_SIZE; addr < 0x100000; addr += PAGE_SIZE)
    {
        uint64_t flags = PAGE_WRITE;
        if (addr < 0x8000 || addr >= 0xC000)
        {
            flags |= PAGE_NX;
        }

        if (!bios_map_page(root, addr, addr, flags))
        {
            return 0;
        }
    }

    /* Reuse the program headers already checked by elf64_load. */
    const uint8_t* ph = file + (uint32_t)read_le64(file + 32);
    uint32_t count = read_le16(file + 56);

    for (uint32_t i = 0; i < count; ++i, ph += 56)
    {
        if (read_le32(ph) != 1) /* PT_LOAD */
        {
            continue;
        }

        uint64_t size = read_le64(ph + 40);
        if (size == 0)
        {
            continue;
        }

        uint32_t elf_flags = read_le32(ph + 4);
        uint64_t flags = (elf_flags & 2) ? PAGE_WRITE : 0; /* PF_W */
        if ((elf_flags & 1) == 0)                        /* PF_X */
        {
            flags |= PAGE_NX;
        }

        uint64_t start = read_le64(ph + 16);
        uint64_t page = start & ~UINT64_C(0xFFF);
        uint64_t last = (start + size - 1) & ~UINT64_C(0xFFF);

        for (;; page += PAGE_SIZE)
        {
            uint32_t phys = image->physical_base + (uint32_t)(page - image->virtual_base);

            if (!bios_map_page(root, page, phys, flags))
            {
                return 0;
            }
            if (page == last)
            {
                break;
            }
        }
    }

    /* These objects must remain readable after the kernel entry jump. */
    if (!map_identity_range(root, boot_info_address, 4096u, PAGE_WRITE | PAGE_NX) ||
        !map_identity_range(root, memory_map_address, memory_map_bytes, PAGE_WRITE | PAGE_NX) ||
        !map_identity_range(root, stack_address, stack_bytes, PAGE_WRITE | PAGE_NX))
    {
        return 0;
    }

    return root;
}


#define BIOS_E820_MAX_ENTRIES 64u
#define NYOS_BOOT_MAX_RANGES (BIOS_E820_MAX_ENTRIES + MEMORY_MAX_ALLOCATIONS + 2u)
#define NYOS_BOOT_MAX_MAP_ENTRIES (2u * NYOS_BOOT_MAX_RANGES)

struct nyos_boot_range
{
    uint64_t begin;
    uint64_t end;
    uint64_t attributes;
    uint32_t type;
    uint32_t priority;
};

/*
    Convert E820 plus bootloader reservations into the shared NYOS map.
    The output is sorted, non-overlapping, page-granular, and uses byte lengths.
*/
static uint64_t build_nyos_memory_map(struct nyos_memory_map_entry* output, uint64_t output_capacity, const struct e820_entry* e820, uint32_t e820_count, const struct elf64_image* image)
{
    struct nyos_boot_range ranges[NYOS_BOOT_MAX_RANGES];
    uint32_t range_count = 0;

    for (uint32_t i = 0; i < e820_count; ++i)
    {
        if (e820[i].length == 0 || e820[i].length > UINT64_MAX - e820[i].base)
        {
            continue;
        }

        uint64_t begin = e820[i].base;
        uint64_t end = begin + e820[i].length;
        uint32_t type;
        uint32_t priority;

        switch (e820[i].type)
        {
            case 1:
                type = NYOS_MEMORY_USABLE;
                priority = 1;
                if (begin > UINT64_MAX - 0xFFFu)
                {
                    continue;
                }
                begin = (begin + 0xFFFu) & ~UINT64_C(0xFFF);
                end &= ~UINT64_C(0xFFF);
                break;
            case 3:
                type = NYOS_MEMORY_ACPI_RECLAIMABLE;
                priority = 5;
                begin &= ~UINT64_C(0xFFF);
                if (end > UINT64_MAX - 0xFFFu) return 0;
                end = (end + 0xFFFu) & ~UINT64_C(0xFFF);
                break;
            case 4:
                type = NYOS_MEMORY_ACPI_NVS;
                priority = 6;
                begin &= ~UINT64_C(0xFFF);
                if (end > UINT64_MAX - 0xFFFu) return 0;
                end = (end + 0xFFFu) & ~UINT64_C(0xFFF);
                break;
            case 5:
                type = NYOS_MEMORY_BAD;
                priority = 12;
                begin &= ~UINT64_C(0xFFF);
                if (end > UINT64_MAX - 0xFFFu) return 0;
                end = (end + 0xFFFu) & ~UINT64_C(0xFFF);
                break;
            default:
                type = NYOS_MEMORY_RESERVED;
                priority = 8;
                begin &= ~UINT64_C(0xFFF);
                if (end > UINT64_MAX - 0xFFFu) return 0;
                end = (end + 0xFFFu) & ~UINT64_C(0xFFF);
                break;
        }

        if (begin < end)
        {
            ranges[range_count++] = (struct nyos_boot_range) {begin, end, e820[i].attributes, type, priority};
        }
    }

    /* The BIOS loader owns the first MiB regardless of E820's RAM report. */
    ranges[range_count++] = (struct nyos_boot_range) {0, 0x100000, 0, NYOS_MEMORY_RESERVED, 10};

    uint32_t allocation_count = 0;
    const struct memory_allocation* allocations = memory_allocations(&allocation_count);
    for (uint32_t i = 0; i < allocation_count; ++i)
    {
        uint64_t begin = allocations[i].base;
        uint64_t end = begin + allocations[i].length;
        ranges[range_count++] = (struct nyos_boot_range) {begin, end, 0, NYOS_MEMORY_BOOTLOADER_RECLAIMABLE, 11};
    }

    /* The kernel reservation overrides the generic bootloader allocation. */
    ranges[range_count++] = (struct nyos_boot_range) {image->physical_base, (uint64_t)image->physical_base + image->size, 0, NYOS_MEMORY_KERNEL_AND_MODULES, 13};

    uint64_t output_count = 0;
    uint64_t cursor = 0;

    for (;;)
    {
        uint64_t next = UINT64_MAX;
        uint32_t best_priority = 0;
        uint32_t best_type = NYOS_MEMORY_RESERVED;
        uint64_t best_attributes = 0;

        for (uint32_t i = 0; i < range_count; ++i)
        {
            const struct nyos_boot_range* range = &ranges[i];

            if (cursor < range->begin)
            {
                if (range->begin < next)
                {
                    next = range->begin;
                }
            }
            else if (cursor < range->end)
            {
                if (range->end < next)
                {
                    next = range->end;
                }
                if (range->priority > best_priority)
                {
                    best_priority = range->priority;
                    best_type = range->type;
                    best_attributes = range->attributes;
                }
            }
        }

        if (next == UINT64_MAX)
        {
            break;
        }

        if (best_priority != 0 && cursor < next)
        {
            if (best_type == NYOS_MEMORY_BOOTLOADER_RECLAIMABLE || best_type == NYOS_MEMORY_KERNEL_AND_MODULES)
            {
                for (uint32_t i = 0; i < e820_count; ++i)
                {
                    uint64_t e820_end = e820[i].base + e820[i].length;
                    if (e820[i].type == 1 && e820[i].base <= cursor && cursor < e820_end)
                    {
                        best_attributes = e820[i].attributes;
                        break;
                    }
                }
            }

            if (output_count != 0)
            {
                struct nyos_memory_map_entry* previous = &output[output_count - 1];
                if (previous->type == best_type && previous->attributes == best_attributes && previous->base + previous->length == cursor)
                {
                    previous->length += next - cursor;
                }
                else
                {
                    if (output_count == output_capacity)
                    {
                        return 0;
                    }
                    output[output_count++] = (struct nyos_memory_map_entry) {cursor, next - cursor, best_type, 0, best_attributes};
                }
            }
            else
            {
                if (output_count == output_capacity)
                {
                    return 0;
                }
                output[output_count++] = (struct nyos_memory_map_entry) {cursor, next - cursor, best_type, 0, best_attributes};
            }
        }

        cursor = next;
    }

    return output_count;
}

/*
	Runs the BIOS loader.
	Input: Map address, entry count, boot drive.
	Output: Never returns.
*/
_Noreturn void bios_main(uint32_t map_address, uint32_t entry_count, uint32_t boot_drive)
{
    const char* message = "BIOS loader: C11 reached";

    volatile uint16_t* screen = (volatile uint16_t*)0xB8000;

    for (uint32_t i = 0; message[i] != '\0'; ++i) 
    {
        screen[80 + i] = (uint16_t)(0x0700u | (uint8_t)message[i]);
    }

    debug_puts(message);
    debug_puts("\n");

    /* Validate the arguments supplied by our assembly startup. */
    if (map_address != 0xC000 || entry_count == 0 || entry_count > 64 || boot_drive > 0xFF)
    {
        debug_puts("Invalid boot arguments\n");
        bios_halt();
    }

    /* Interpret the existing buffer as an array of E820 entries. */
    const struct e820_entry* map = (const struct e820_entry*)(uintptr_t)map_address;

    debug_puts("Boot drive: ");
    debug_dec(boot_drive);

    debug_puts("\nE820 entries: ");
    debug_dec(entry_count);
    debug_puts("\n");

    for (uint32_t i = 0; i < entry_count; ++i) 
    {
        debug_puts("Entry ");
        debug_dec(i);

        debug_puts(" base=");
        debug_hex64(map[i].base);

        debug_puts(" length=");
        debug_hex64(map[i].length);

        debug_puts(" type=");
        debug_dec(map[i].type);

        if (map[i].type == 1) 
        {
            debug_puts(" (usable RAM)");
        }

        debug_puts("\n");
    }

    debug_puts("Memory-map dump complete\n");
    if (!memory_init(map, entry_count)) 
    {
        debug_puts("Memory allocator initialization failed\n");
        bios_halt();
    }
    
    /* The ELF slot begins with a four-byte file size. */
    const volatile uint32_t* slot_size = (const volatile uint32_t*)(uintptr_t)0x10000;
    const volatile uint8_t* source = (const volatile uint8_t*)(uintptr_t)0x10004;
    uint32_t size = *slot_size;

    if (size < 4 || size > 64u * 512u - 4u || source[0] != 0x7F || source[1] != 'E' || source[2] != 'L' || source[3] != 'F')
    {
        debug_puts("Invalid ELF payload slot\n");
        bios_halt();
    }

    uint32_t address = memory_alloc_pages((size + 4095u) / 4096u);
    if (address == 0)
    {
        debug_puts("Cannot allocate ELF buffer\n");
        bios_halt();
    }

    uint8_t* destination = (uint8_t*)(uintptr_t)address;
    for (uint32_t i = 0; i < size; ++i)
    {
        destination[i] = source[i];
    }

    debug_puts("ELF staged: ");
    debug_dec(size);
    debug_puts(" bytes at ");
    debug_hex64(address);
    debug_puts("\n");

    struct elf64_image image;
    uint32_t segments = elf64_load(destination, size, &image);
    if (segments == 0)
    {
        debug_puts("ELF64 load failed\n");
        bios_halt();
    }

    debug_puts("ELF64 entry: ");
    debug_hex64(image.entry);
    debug_puts("\nLoadable segments: ");
    debug_dec(segments);
    debug_puts("\nELF64 physical base: ");
    debug_hex64(image.physical_base);
    debug_puts("\nELF64 virtual base: ");
    debug_hex64(image.virtual_base);
    debug_puts("\nELF64 image bytes: ");
    debug_dec(image.size);
    debug_puts("\nELF64 segments loaded\n");

    /*
        Allocate every object that the NYOS kernel must read after the handoff.
        The map buffer is sized for the worst-case number of split ranges.
    */
    uint32_t boot_info_address = memory_alloc_pages(1);
    uint32_t memory_map_pages = (uint32_t)((NYOS_BOOT_MAX_MAP_ENTRIES * sizeof(struct nyos_memory_map_entry) + 4095u) / 4096u);
    uint32_t memory_map_address = memory_alloc_pages(memory_map_pages);
    uint32_t stack_pages = 16;
    uint32_t stack_address = memory_alloc_pages(stack_pages);

    if (boot_info_address == 0 || memory_map_address == 0 || stack_address == 0)
    {
        debug_puts("Boot protocol allocation failed\n");
        bios_halt();
    }

    uint32_t memory_map_bytes = memory_map_pages * 4096u;
    uint32_t stack_bytes = stack_pages * 4096u;

    if (image.physical_base != image.virtual_base)
    {
        debug_puts("V1 requires an identity-mapped kernel\n");
        bios_halt();
    }

    uint32_t pml4 = build_page_tables(destination, &image, boot_info_address, memory_map_address, memory_map_bytes, stack_address, stack_bytes);
    if (pml4 == 0)
    {
        debug_puts("Page table build failed\n");
        bios_halt();
    }

    uint64_t* entry = page_entry(pml4, image.entry, false);
    uint32_t expected = image.physical_base + (uint32_t)(image.entry - image.virtual_base);

    if (entry == NULL || (*entry & (PAGE_PRESENT | PAGE_NX)) != PAGE_PRESENT || (*entry & PAGE_MASK) != (expected & ~0xFFFu))
    {
        debug_puts("Entry mapping check failed\n");
        bios_halt();
    }

struct nyos_memory_map_entry* nyos_map =
        (struct nyos_memory_map_entry*)(uintptr_t)memory_map_address;
    uint64_t nyos_map_count = build_nyos_memory_map(
        nyos_map, NYOS_BOOT_MAX_MAP_ENTRIES, map, entry_count, &image);

    if (nyos_map_count == 0)
    {
        debug_puts("NYOS memory map construction failed\n");
        bios_halt();
    }

    struct nyos_boot_info* boot_info =
        (struct nyos_boot_info*)(uintptr_t)boot_info_address;
    uint8_t* boot_info_bytes = (uint8_t*)boot_info;
    for (uint32_t i = 0; i < sizeof(*boot_info); ++i)
    {
        boot_info_bytes[i] = 0;
    }

    boot_info->magic = NYOS_BOOT_INFO_MAGIC;
    boot_info->version = NYOS_BOOT_INFO_VERSION;
    boot_info->size = sizeof(*boot_info);
    boot_info->firmware_type = NYOS_FIRMWARE_BIOS;
    boot_info->flags = 0;
    boot_info->memory_map_address = memory_map_address;
    boot_info->memory_map_entry_count = nyos_map_count;
    boot_info->kernel_physical_base = image.physical_base;
    boot_info->kernel_virtual_base = image.virtual_base;
    boot_info->kernel_size = image.size;
    boot_info->initramfs_address = 0;
    boot_info->initramfs_size = 0;

    debug_puts("NYOS BootInfo ready; entries: ");
    debug_dec((uint32_t)nyos_map_count);
    debug_puts("\nPML4 at ");
    debug_hex64(pml4);
    debug_puts("\nBootInfo at ");
    debug_hex64(boot_info_address);
    debug_puts("\nJumping to kernel with RDI=BootInfo\n");

    uint64_t stack_top = (uint64_t)stack_address + stack_bytes;
    bios_enter_long_mode(pml4, image.entry, stack_top, boot_info_address);

    debug_puts("CPU lacks long mode, NX, or required CPU features\n");
    bios_halt();
}
