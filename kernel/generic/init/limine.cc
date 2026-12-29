/* Copyright (c) 2024, Mikhail Kovalev
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice, this
 *    list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 *
 * 3. Neither the name of the copyright holder nor the names of its
 *    contributors may be used to endorse or promote products derived from
 *    this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
 * CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

// Nice code!
#if defined(__x86_64__) || defined(__riscv) || defined(__loongarch64) || defined(__m68k__) || defined(__aarch64__)


#include "limine.h"
#include <inttypes.h>

#include "../memory/paging.hh"
#include "../memory/pmm.hh"
#include "../memory/temp_mapper.hh"
#include "../memory/vmm.hh"

#include <platform/dtb.hh>
#include <kern_logger/kern_logger.hh>
#include <memory/mem_object.hh>
#include <paging/arch_paging.hh>
#include <processes/tasks.hh>

#ifdef ENABLE_ACPI
#include <uacpi/uacpi.h>
#include <uacpi/event.h>
#include <uacpi/uacpi.h>
#include <uacpi/kernel_api.h>
#endif

#include "kernel_pages.hh"
#include "common.hh"

using namespace kernel;
using namespace kernel::pmm;
using namespace kernel::log;
using namespace kernel::paging;
using namespace kernel::proc;

extern "C" void limine_main();
extern "C" void _limine_entry();

[[gnu::used, gnu::aligned(8), gnu::section(".limine")]] static volatile uint64_t limine_base_revision[] = LIMINE_BASE_REVISION(6);

[[gnu::used, gnu::aligned(8), gnu::section(".limine")]] static volatile limine_bootloader_info_request boot_request = {
        .id       = LIMINE_BOOTLOADER_INFO_REQUEST_ID,
        .revision = 0,
        .response = nullptr,
};

[[gnu::used, gnu::aligned(8), gnu::section(".limine")]] static volatile limine_memmap_request memory_request = {
    .id       = LIMINE_MEMMAP_REQUEST_ID,
    .revision = 0,
    .response = nullptr,
};

[[gnu::used, gnu::aligned(8), gnu::section(".limine")]] static volatile limine_entry_point_request entry_point_request = {
    .id       = LIMINE_ENTRY_POINT_REQUEST_ID,
    .revision = 0,
    .response = nullptr,
    .entry    = _limine_entry,
};

[[gnu::used, gnu::aligned(8), gnu::section(".limine")]] static volatile limine_executable_address_request kernel_address_request = {
    .id       = LIMINE_EXECUTABLE_ADDRESS_REQUEST_ID,
    .revision = 0,
    .response = nullptr,
};

[[gnu::used, gnu::aligned(8), gnu::section(".limine")]] static volatile limine_hhdm_request hhdm_request = {
    .id       = LIMINE_HHDM_REQUEST_ID,
    .revision = 0,
    .response = nullptr,
};

[[gnu::used, gnu::aligned(8), gnu::section(".limine")]] static volatile limine_paging_mode_request paging_request = {
    .id       = LIMINE_PAGING_MODE_REQUEST_ID,
    .revision = 0,
    .response = nullptr,
    #ifdef __riscv
    .mode = LIMINE_PAGING_MODE_RISCV_SV57,
    .max_mode = LIMINE_PAGING_MODE_RISCV_SV57,
    #elif defined(__x86_64__)
    .mode = LIMINE_PAGING_MODE_X86_64_5LVL,
    .max_mode = LIMINE_PAGING_MODE_X86_64_5LVL,
    #elif defined(__aarch64__)
    .mode = LIMINE_PAGING_MODE_AARCH64_5LVL,
    .max_mode = LIMINE_PAGING_MODE_AARCH64_5LVL,
    #else
    .mode = 0,
    #endif
};

[[gnu::used, gnu::aligned(8), gnu::section(".limine")]] static volatile limine_rsdp_request rsdp_request = {
    .id       = LIMINE_RSDP_REQUEST_ID,
    .revision = 0,
    .response = nullptr,
};

[[gnu::used, gnu::aligned(8), gnu::section(".limine")]] static volatile limine_framebuffer_request fb_req = {
    .id       = LIMINE_FRAMEBUFFER_REQUEST_ID,
    .revision = 0,
    .response = nullptr,
};

[[gnu::used, gnu::aligned(8), gnu::section(".limine")]] static volatile limine_module_request module_request = {
    .id                    = LIMINE_MODULE_REQUEST_ID,
    .revision              = 1,
    .response              = nullptr,
    .internal_module_count = 0,
    .internal_modules      = nullptr,
};

[[gnu::used, gnu::aligned(8), gnu::section(".limine")]] static volatile limine_dtb_request dtb_request = {
    .id       = LIMINE_DTB_REQUEST_ID,
    .revision = 0,
    .response = nullptr,
};

[[gnu::used, gnu::aligned(8), gnu::section(".limine")]] static volatile limine_riscv_bsp_hartid_request hartid_request = {
    .id = LIMINE_RISCV_BSP_HARTID_REQUEST_ID,
    .revision = 0,
    .response = nullptr,
};

[[gnu::used, gnu::aligned(8), gnu::section(".limine.begin")]] static volatile uint64_t limine_start[] = LIMINE_REQUESTS_START_MARKER;

[[gnu::used, gnu::aligned(8), gnu::section(".limine.end")]] static volatile uint64_t limine_end[] = LIMINE_REQUESTS_END_MARKER;

extern void hcf();

static Temp_Mapper *temp_temp_mapper = nullptr;

    // Temporary temporary mapper
#ifdef __x86_64__
#include <x86_asm.hh>
#elif defined(__m68k__)
#include <paging/m68k_temp_mapper.hh>
#endif

u64 hhdm_offset = 0;

ptable_top_ptr_t kernel_ptable_top = 0;

static pmos::containers::vector<limine_memmap_entry> *limine_memory_regions = nullptr;

    #ifdef __x86_64__
extern ulong idle_cr3;
    #elif defined(__riscv)
namespace kernel::riscv64::paging
{
extern ulong idle_pt;
}
    #elif defined(__aarch64__)
extern u64 kernel_page_table;
    #endif

extern phys_addr_t temp_alloc_base;
extern phys_addr_t temp_alloc_size;
extern phys_addr_t temp_alloc_reserved;
extern long temp_alloc_entry_id;

static void init_fb()
{
    if (!fb_req.response)
        return;

    struct limine_framebuffer_response r;
    copy_from_phys((ulong)fb_req.response - hhdm_offset, &r, sizeof(r));

    limine_framebuffer *framebuffers[r.framebuffer_count];
    copy_from_phys((ulong)r.framebuffers - hhdm_offset, framebuffers,
                   r.framebuffer_count * sizeof(limine_framebuffer *));

    if (r.framebuffer_count != 0) {
        limine_framebuffer fb;
        copy_from_phys((ulong)framebuffers[0] - hhdm_offset, &fb, sizeof(fb));

        phys_addr_t phys_addr = (char *)fb.address - (char *)hhdm_offset;

        init_kernel_fb(phys_addr, fb.width, fb.height, fb.pitch, fb.bpp, fb.red_mask_size,
                       fb.red_mask_shift, fb.green_mask_size, fb.green_mask_shift,
                       fb.blue_mask_size, fb.blue_mask_shift, fb.memory_model);
    }
}

#ifdef __aarch64__
void init_paging(unsigned va_bits);
#endif

#ifdef __m68k__
void init_uart();
#endif

void construct_paging()
{
    serial_logger.printf("Finding the largest memory region...\n");
    limine_memmap_response *r = memory_request.response;
    if (r == nullptr) {
        hcf();
    }
    limine_memmap_response resp = *r;

    hhdm_offset = hhdm_request.response->offset;
    direct_map_location = (void *)hhdm_request.response->offset;

    for (uint64_t i = 0; i < resp.entry_count; i++) {
        uint64_t type = resp.entries[i]->type;
        if (type == LIMINE_MEMMAP_USABLE) {
            if (temp_alloc_size < resp.entries[i]->length) {
                temp_alloc_base     = resp.entries[i]->base;
                temp_alloc_size     = resp.entries[i]->length;
                temp_alloc_entry_id = i;
            }
        }

        // Print memory map
        serial_logger.printf(" Memory map region %" PRIu64 ": 0x%" PRIx64 " - 0x%" PRIx64
                             ", type %" PRIu64 "\n",
                             i, resp.entries[i]->base,
                             resp.entries[i]->base + resp.entries[i]->length,
                             resp.entries[i]->type);
    }

    serial_logger.printf("Found the largest memory region at 0x%" PRIx64 ", size 0x%" PRIx64 "\n",
                         static_cast<u64>(temp_alloc_base), static_cast<u64>(temp_alloc_size));

    serial_logger.printf("Initializing paging...\n");

    #ifdef __riscv
    auto rr                                        = paging_request.response;
    kernel::riscv64::paging::riscv64_paging_levels = rr->mode + 3;
    serial_logger.printf("Using %i paging levels\n",
                         kernel::riscv64::paging::riscv64_paging_levels);
    #elif defined(__x86_64__)
    auto rr = paging_request.response;
    if (rr->mode == LIMINE_PAGING_MODE_X86_64_5LVL) {
        kernel::x86_64::paging::use_5lvl_paging = true;
        serial_logger.printf("Using 5-level paging\n");
    }
    #elif defined(__aarch64__)
    unsigned va_bits = 48;
    auto rr = paging_request.response;
    if (rr->mode == LIMINE_PAGING_MODE_AARCH64_5LVL) {
        va_bits = 52;
    }

    init_paging(va_bits);
    #endif

    // While we're here, initialize virtmem
    #ifdef __riscv
    const u64 heap_space_shift = 12 + (kernel::riscv64::paging::riscv64_paging_levels - 1) * 9;
    #elif defined(__x86_64__)
    const u64 heap_space_shift = 12 + (kernel::x86_64::paging::use_5lvl_paging ? 4 : 3) * 9;
    #elif defined(__aarch64__)
    const u64 heap_space_shift = va_bits - 9;
    #else
    const u64 heap_space_shift = 12 + 27;
    #endif

    const u64 heap_space_start = (-1UL) << (heap_space_shift + 8);
    const u64 heap_addr_size   = -heap_space_start;

    kernel::vmm::ReservedEntry reserved_entries[4];
    size_t reserved_count = 0;

    #if defined(USE_SOFTWARE_DIRECT_MAP)
    phys_addr_t ram_limit = 0;
    for (uint64_t i = 0; i < resp.entry_count; i++) {
        if (resp.entries[i]->type == LIMINE_MEMMAP_USABLE
            || resp.entries[i]->type == LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE
            || resp.entries[i]->type == LIMINE_MEMMAP_EXECUTABLE_AND_MODULES)
            ram_limit = resp.entries[i]->base + resp.entries[i]->length;
    }
    reserved_entries[reserved_count++] = {direct_map_location, ram_limit};
    #elif defined(USE_HARDWARE_DIRECT_MAP)
    loongarch64::paging::set_dmws(true);
    #endif

    const size_t PAGE_MASK = PAGE_SIZE - 1;
    void *kernel_start     = (void *)(((size_t)_kernel_start + PAGE_MASK) & ~PAGE_MASK);
    const size_t kernel_size =
        ((char *)_kernel_end - (char *)kernel_start + PAGE_SIZE - 1) & ~PAGE_MASK;
    reserved_entries[reserved_count++] = {kernel_start, kernel_size};
    vmm::virtmem_init((void *)heap_space_start, heap_addr_size, reserved_entries, reserved_count);

    kernel_ptable_top = pmm::get_memory_for_kernel(1);
    clear_page(kernel_ptable_top);

    // TODO: This is a mess
    #ifdef __x86_64__
    idle_cr3 = kernel_ptable_top;
    #elif defined(__riscv)
    riscv64::paging::idle_pt = kernel_ptable_top;
    #elif defined(__aarch64__)
    kernel_page_table = kernel_ptable_top;
    #endif

    #ifdef USE_SOFTWARE_DIRECT_MAP
    auto map_entry = [=](u64 first, u64 last) {
        u64 base = resp.entries[first]->base;
        u64 size = resp.entries[last]->base + resp.entries[last]->length - base;
        Page_Table_Arguments arg = {.readable           = true,
                                           .writeable          = true,
                                           .user_access        = false,
                                           .global             = true,
                                           .execution_disabled = true,
                                           .extra              = PAGING_FLAG_NOFREE,
                                           .cache_policy       = paging::Memory_Type::Normal};
        auto result = map_kernel_pages(base, (void *)((char *)direct_map_location + base), size, arg);
        if (result)
            panic("Failed to map memory region into kernel\n");
    };

    u64 first_ram = -1;
    for (uint64_t i = 0; i < resp.entry_count; i++) {
        if (resp.entries[i]->type == LIMINE_MEMMAP_USABLE
            || resp.entries[i]->type == LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE
            || resp.entries[i]->type == LIMINE_MEMMAP_EXECUTABLE_AND_MODULES) {
                if (first_ram == -1) {
                    first_ram = i;
                } else if (resp.entries[i-1]->base + resp.entries[i-1]->length != resp.entries[i]->base) {
                    map_entry(first_ram, i - 1);
                    first_ram = i;
                }
                continue;
            }
            if (first_ram != -1)
                map_entry(first_ram, i - 1);
            first_ram = -1;
        }
    if (first_ram != -1)
        map_entry(first_ram, resp.entry_count - 1);
    #elif defined(__m68k__)
    void *temp_mapper_start = vmm::kernel_space_allocator.virtmem_alloc_aligned(
        16, 4); // 16 pages aligned to 16 pages boundary
    temp_temp_mapper = kernel::m68k::paging::get_temp_temp_mapper(temp_mapper_start, kernel_ptable_top);
    #endif

    kernel_phys_base = kernel_address_request.response->physical_base;
    map_kernel_pages(kernel_ptable_top, kernel_phys_base);

    serial_logger.printf("Switching to in-kernel page table...\n");

    apply_page_table(kernel_ptable_top);

    serial_logger.printf("Paging initialized!\n");

    #ifdef __m68k__
    global_temp_mapper = temp_temp_mapper;
    init_uart();
    #endif

    init_fb();
    pmos::containers::vector<limine_memmap_entry *> regions;
    if (!regions.resize(resp.entry_count))
        panic("Failed to reserve memory for regions");

    serial_logger.printf("Copying memory regions...\n");

    copy_from_phys((ulong)resp.entries - hhdm_offset, regions.data(),
                   resp.entry_count * sizeof(limine_memmap_entry *));

    limine_memory_regions = new pmos::containers::vector<limine_memmap_entry> {};
    if (!limine_memory_regions)
        panic("Failed to allocate memory for memory_regions");

    pmos::containers::vector<limine_memmap_entry> &regions_data = *limine_memory_regions;
    if (!regions_data.resize(resp.entry_count))
        panic("Failed to reserve memory for regions_data");

    for (size_t i = 0; i < resp.entry_count; i++) {
        copy_from_phys((ulong)regions[i] - hhdm_offset, &regions_data[i],
                       sizeof(limine_memmap_entry));
    }

    if (!memory_map.reserve(regions.size()))
        panic("Could not allocate memory for memory map");

    for (auto region: regions_data) {
        MemoryRegionType type;
        switch (region.type) {
        case LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE:
        case LIMINE_MEMMAP_EXECUTABLE_AND_MODULES:
            type = MemoryRegionType::UsableReservedOnBoot;
            break;
        case LIMINE_MEMMAP_USABLE:
            type = MemoryRegionType::Usable;
            break;
        case LIMINE_MEMMAP_RESERVED_MAPPED:
        case LIMINE_MEMMAP_RESERVED:
            type = MemoryRegionType::Reserved;
            break;
        case LIMINE_MEMMAP_ACPI_RECLAIMABLE:
            type = MemoryRegionType::ACPIReclaimable;
            break;
        case LIMINE_MEMMAP_ACPI_NVS:
            type = MemoryRegionType::ACPINVS;
            break;
        case LIMINE_MEMMAP_BAD_MEMORY:
            type = MemoryRegionType::BadMemory;
            break;
        case LIMINE_MEMMAP_FRAMEBUFFER:
            type = MemoryRegionType::Framebuffer;
            break;
        default:
            type = MemoryRegionType::Unknown;
            break;
        }

        if (region.length == 0) {
            serial_logger.printf("BOOTLOADER BUG: Memory region with size 0, base 0x%" PRIx64 ", type %i\n",
                                 static_cast<u64>(region.base), static_cast<int>(region.type));
            continue;
        }

        memory_map.push_back({
            .start = static_cast<u64>(region.base),
            .size  = static_cast<u64>(region.length),
            .type  = type,
        });
    }

    init_pmm(kernel_ptable_top);
}

void init_modules()
{
    limine_module_response *resp = module_request.response;
    if (resp == nullptr)
        return;

    const u64 resp_phys = (ulong)resp - hhdm_offset;
    limine_module_response r;
    copy_from_phys(resp_phys, &r, sizeof(r));

    pmos::containers::vector<limine_file *> modules;
    if (!modules.resize(r.module_count))
        panic("Failed to reserve memory for modules");

    const u64 files_phys = (ulong)r.modules - hhdm_offset;
    copy_from_phys(files_phys, modules.data(), r.module_count * sizeof(limine_file *));

    if (!::modules.reserve(r.module_count))
        panic("Failed to reserve memory for modules");

    const u64 page_mask = PAGE_SIZE - 1;
    for (auto &mm: modules) {
        limine_file f;
        copy_from_phys((ulong)mm - hhdm_offset, &f, sizeof(f));
        boot_module m = {
            .path      = capture_from_phys((ulong)f.path - hhdm_offset),
            .cmdline   = capture_from_phys((ulong)f.string - hhdm_offset),
            .phys_addr = (ulong)f.address - hhdm_offset,
            .size      = f.size,
            .object    = Mem_Object::create_from_phys((ulong)f.address - hhdm_offset,
                                                      (f.size + page_mask) & ~page_mask, true),
        };

        serial_logger.printf("Module: %s, cmdline: %s\n", m.path.c_str(), m.cmdline.c_str());
        ::modules.push_back(m);
    }

    init_initrd();
}

pmos::containers::vector<klib::unique_ptr<load_tag_generic>> construct_load_tag_framebuffer()
{
    pmos::containers::vector<klib::unique_ptr<load_tag_generic>> tags {};

    if (fb_req.response == nullptr)
        return tags;

    struct limine_framebuffer_response r;
    copy_from_phys((ulong)fb_req.response - hhdm_offset, &r, sizeof(r));

    limine_framebuffer *framebuffers[r.framebuffer_count];
    copy_from_phys((ulong)r.framebuffers - hhdm_offset, framebuffers,
                   r.framebuffer_count * sizeof(limine_framebuffer *));

    if (!tags.reserve(r.framebuffer_count))
        panic("Failed to reserve memory for tags");

    for (size_t i = 0; i < r.framebuffer_count; i++) {
        limine_framebuffer fb;
        copy_from_phys((ulong)framebuffers[i] - hhdm_offset, &fb, sizeof(fb));

        klib::unique_ptr<load_tag_generic> tag = (load_tag_generic *)new load_tag_framebuffer;
        if (!tag) {
            panic("Failed to allocate memory for framebuffer tag");
            tags.clear();
            return tags;
        }
        tag->tag            = LOAD_TAG_FRAMEBUFFER;
        tag->flags          = 0;
        tag->offset_to_next = sizeof(load_tag_framebuffer);

        load_tag_framebuffer *desc = (load_tag_framebuffer *)tag.get();
        desc->framebuffer_addr     = (ulong)fb.address - hhdm_offset;
        desc->framebuffer_pitch    = fb.pitch;
        desc->framebuffer_width    = fb.width;
        desc->framebuffer_height   = fb.height;
        desc->framebuffer_bpp      = fb.bpp;
        desc->memory_model         = fb.memory_model;
        desc->red_mask_size        = fb.red_mask_size;
        desc->red_mask_shift       = fb.red_mask_shift;
        desc->green_mask_size      = fb.green_mask_size;
        desc->green_mask_shift     = fb.green_mask_shift;
        desc->blue_mask_size       = fb.blue_mask_size;
        desc->blue_mask_shift      = fb.blue_mask_shift;
        desc->unused[0]            = 0;

        tags.push_back(klib::move(tag));
    }

    return tags;
}

klib::unique_ptr<load_tag_generic> construct_load_tag_fdt()
{
    if (not dtb_object)
        return nullptr;

    klib::unique_ptr<load_tag_generic> tag = (load_tag_generic *)new load_tag_fdt;

    auto t               = (load_tag_fdt *)tag.get();
    t->header            = LOAD_TAG_FDT_HEADER;
    t->fdt_memory_object = dtb_object->get_id();
    t->start_offset      = 0; // TODO?
    t->mem_object_size   = dtb_object->size_bytes();

    return tag;
}

namespace kernel::paging
{
extern klib::shared_ptr<Page_Table> idle_page_table;
}

void init(void);
void init_scheduling(u64 boot_cpu_id);
pmos::containers::vector<u64> initialize_cpus(const pmos::containers::vector<u64> &hartids);
void *get_cpu_start_func();

void init_task1()
{
    // Find task 1 module.
    // For now, just search for "bootstrap"
    boot_module *task1 = nullptr;
    const klib::string bootstrap = "bootstrap";
    for (auto &m: modules) {
        serial_logger.printf("Module %s\n", m.cmdline.c_str());
        if (m.cmdline == bootstrap) {
            task1 = &m;
            break;
        }
    }

    if (task1 == nullptr) {
        serial_logger.printf("Task 1 not found\n");
        hcf();
    }

    serial_logger.printf("Task 1 found: %s\n", task1->path.c_str());

    // Create new task and load ELF into it
    auto task = TaskDescriptor::create(nullptr, TaskDescriptor::PrivilegeLevel::User);
    if (!task)
        panic("Failed to create task");
    task->name = "bootstrap";
    serial_logger.printf("Loading ELF...\n");

    auto group = proc::TaskGroup::create_for_task(task);
    if (!group)
        panic("Failed to create task group for task 1");

    auto object = ipc::MemObjectRight::create_for_group(task1->object, group.val, -1);
    if (!object)
        panic("Failed to create memory object right for task 1");

    // Pass the modules to the task
    pmos::containers::vector<klib::unique_ptr<load_tag_generic>> tags;
    tags = construct_load_tag_framebuffer();

    auto t = construct_load_tag_rsdp();
    if (t && !tags.push_back(klib::move(t)))
        panic("Failed to add RSDP tag");

    t = construct_load_tag_fdt();
    if (t && !tags.push_back(klib::move(t)))
        panic("Failed to add FDT tag");

    t = construct_load_tag_for_modules(group.val);
    if (t && !tags.push_back(klib::move(t)))
        panic("Failed to add modules tag");

    t = construct_load_tag_platform(group.val);
    if (t && !tags.push_back(klib::move(t)))
        panic("Failed to add platform tag");

    auto p = task->atomic_load_elf(object.val, task1->path, tags, group.val);
    if (!p.success() || !p.val)
        panic("Failed to load task 1: %" PRId64, p.result);
}


void init_acpi()
{
#ifdef ENABLE_ACPI
    if (rsdp_request.response == nullptr) {
        serial_logger.printf("No RSDP found\n");
        return;
    }

    limine_rsdp_response resp;
    copy_from_phys((ulong)rsdp_request.response - hhdm_offset, &resp, sizeof(resp));

    if (resp.address == 0) {
        serial_logger.printf("RSDP not found\n");
        return;
    }

    u64 addr = (ulong)resp.address - hhdm_offset;
    serial_logger.printf("RSDP found at 0x%" PRIx64 "\n", addr);
   
    init_acpi(addr);
#endif
}

void init_dtb()
{
    if (dtb_request.response == nullptr) {
        return;
    }

    limine_dtb_response resp;
    copy_from_phys((ulong)dtb_request.response - hhdm_offset, &resp, sizeof(resp));

    phys_addr_t addr = (phys_addr_t)resp.dtb_ptr - hhdm_offset;
    serial_logger.printf("DTB found at 0x%" PRIx64 "\n", static_cast<u64>(addr));

    init_dtb(addr);
}

u64 bsp_cpu_id = 0;

namespace kernel::sched
{
extern bool other_cpus_online;
}

size_t booted_cpus      = 0;
bool boot_barrier_start = false;

    #if defined(__x86_64__)
extern u64 boot_tsc;
    #endif

void init_smp();
void init_scheduling_on_bsp();

void limine_main()
{
    // if (LIMINE_BASE_REVISION_SUPPORTED(limine_base_revision) == false) {
    //     hcf();
    // }

#ifdef __x86_64__
    boot_tsc = rdtsc();
#endif

    early_detect_cpu_features();

    serial_logger.printf("Hello from pmOS kernel! Booted by limine protocol...\n");
    serial_logger.printf("Kernel start: %p\n", (void *)_kernel_start);

    #ifdef __riscv
    if (hartid_request.response)
        bsp_cpu_id = hartid_request.response->bsp_hartid;
    #endif

    construct_paging();

    serial_logger.printf("Calling global constructors...\n");

    // Call global (C++) constructors
    init();

    init_acpi();
    init_dtb();

    // Init idle task page table
    #if !defined(__loongarch__) && !defined(__m68k__) && !defined(__aarch64__)
    idle_page_table = Page_Table::capture_initial(kernel_ptable_top);
    #else
    idle_page_table = Page_Table::create_empty();
    #endif
    if (!idle_page_table)
        panic("Could not create idle page table");

    #if defined(__x86_64__) || defined(__aarch64__) || defined(__m68k__)
    init_scheduling_on_bsp();
    #else
    init_scheduling(bsp_cpu_id);
    #endif

    // Switch to CPU-local temp mapper
    global_temp_mapper = nullptr;

    init_smp();

    init_modules();
    init_task1();
    serial_logger.printf("Loaded kernel...\n");

    __atomic_add_fetch(&booted_cpus, 1, __ATOMIC_RELAXED);

    // while (__atomic_load_n(&booted_cpus, __ATOMIC_ACQUIRE) < sched::number_of_cpus)
    //     // TODO: this is a potential deadlock with the new TLB shootdown mechanism
    //     ;
    // // All CPUs are booted

    serial_logger.printf("All CPUs booted. Cleaning up...\n");

    // Release bootloader-reserved memory
    for (auto r: *limine_memory_regions) {
        if (r.type == LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE) {
            serial_logger.printf("Releasing bootloader reclaimable 0x%" PRIx64 " - 0x%" PRIx64 "\n",
                                 r.base, r.base + r.length);
            kernel::pmm::free_memory_for_kernel(r.base, r.length / PAGE_SIZE);
        }
    }

    delete limine_memory_regions;

    reclaim_kernel_init_memory();

    bool tmp = true;
    __atomic_store(&boot_barrier_start, &tmp, __ATOMIC_RELEASE);

    serial_logger.printf("Bootstrap CPU entering userspace\n");
}

#endif
