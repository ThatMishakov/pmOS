#include <inttypes.h>
#include <types.hh>
#include <memory/paging.hh>
#include "kernel_pages.hh"
#include <kern_logger/kern_logger.hh>
#include <memory/pmm.hh>
#include <memory/vmm.hh>
#include <elf.h>
#include <memory/temp_mapper.hh>

using namespace kernel;
using namespace kernel::paging;
using namespace kernel::log;
using namespace kernel::pmm;
using namespace kernel::vmm;

extern char __ehdr_start[];

#ifdef __i386__
#include <paging/x86_paging.hh>
using namespace kernel::ia32::paging;
#endif

phys_addr_t kernel::paging::kernel_phys_base = 0;

#if __LONG_WIDTH__ == 32
#define ELF_BITNESS R_LARCH_32
#else
#define ELF_BITNESS R_LARCH_64
#endif

void kernel::map_kernel_pages(ptable_top_ptr_t kernel_pt_top, phys_addr_t kernel_phys)
{
    kernel_phys_base = kernel_phys;

    Elf32_Ehdr *ehdr = (Elf32_Ehdr *)__ehdr_start;

    assert(!memcmp(ehdr->e_ident, ELFMAG, SELFMAG));
    assert(ehdr->e_ident[4] == ELF_BITNESS);

    if (ehdr->e_ident[4] == R_LARCH_64) {
        Elf64_Ehdr *ehdr = (Elf64_Ehdr *)__ehdr_start;

        Elf64_Phdr *phdrs = (Elf64_Phdr *)((char *)_kernel_start + ehdr->e_phoff);
        // The file-header segment identifies the link-time base. Its runtime
        // address may differ when a position-independent kernel is relocated.
        u64 load_bias = 0;
        bool found_header_segment = false;
        for (size_t i = 0; i < ehdr->e_phnum; ++i) {
            if (phdrs[i].p_type == PT_LOAD && phdrs[i].p_offset == 0) {
                load_bias = (u64)_kernel_start - phdrs[i].p_vaddr;
                found_header_segment = true;
                break;
            }
        }
        assert(found_header_segment);

        for (size_t i = 0; i < ehdr->e_phnum; ++i) {
            auto &phdr = phdrs[i];
            if (phdr.p_type != PT_LOAD)
                continue;

            Page_Table_Arguments args = {
                .readable           = (phdr.p_flags & PF_R) != 0,
                .writeable          = (phdr.p_flags & PF_W) != 0,
                .user_access        = false,
                .global             = true,
                .execution_disabled = (phdr.p_flags & PF_X) == 0,
                .extra              = PAGING_FLAG_STRUCT_PAGE,
            };

            const ulong PAGE_MASK = PAGE_SIZE - 1;

            size_t offset = phdr.p_vaddr & PAGE_MASK;
            void *virt_addr = (void *)(phdr.p_vaddr + load_bias - offset);
            phys_addr_t phys_addr = kernel_phys + ((ulong)virt_addr - (ulong)_kernel_start);
            size_t map_size = phdr.p_memsz + offset;
            map_size = (map_size + PAGE_MASK) & ~PAGE_MASK;

            auto result = map_pages(kernel_pt_top, phys_addr, virt_addr, map_size, args);
            if (result)
                panic("Couldn't map kernel segment\n");
        }
    } else if (ehdr->e_ident[4] == R_LARCH_32) {
        Elf32_Ehdr *ehdr = (Elf32_Ehdr *)__ehdr_start;
        assert(!memcmp(ehdr->e_ident, ELFMAG, SELFMAG));
        assert(ehdr->e_ident[4] == ELF_BITNESS);

        Elf32_Phdr *phdrs = (Elf32_Phdr *)((char *)_kernel_start + ehdr->e_phoff);
        for (size_t i = 0; i < ehdr->e_phnum; ++i) {
            auto &phdr = phdrs[i];
            if (phdr.p_type != PT_LOAD)
                continue;

            Page_Table_Arguments args = {
                .readable           = (phdr.p_flags & PF_R) != 0,
                .writeable          = (phdr.p_flags & PF_W) != 0,
                .user_access        = false,
                .global             = true,
                .execution_disabled = (phdr.p_flags & PF_X) == 0,
                .extra              = PAGING_FLAG_STRUCT_PAGE,
            };

            const ulong PAGE_MASK = PAGE_SIZE - 1;

            size_t offset = phdr.p_vaddr & PAGE_MASK;
            void *virt_addr = (void *)(phdr.p_vaddr - offset);
            phys_addr_t phys_addr = kernel_phys + ((ulong)virt_addr - (ulong)_kernel_start);
            size_t map_size = phdr.p_memsz + offset;
            map_size = (map_size + PAGE_MASK) & ~PAGE_MASK;

            auto result = map_pages(kernel_pt_top, phys_addr, virt_addr, map_size, args);
            if (result)
                panic("Couldn't map kernel segment\n");
        }
    } else {
        panic("Invalid ELF header bitness");
    }
}

extern u8 _reclaimable_start, _reclaimable_end;

namespace kernel {
    
void reclaim_kernel_init_memory()
{
    #if defined(__x86_64__) or defined(__i386__)
    // There is no reclaimable memory (yet) on other arches
    ulong start = (ulong)&_reclaimable_start;
    ulong end   = (ulong)&_reclaimable_end;
    assert(start < end);
    assert(start % PAGE_SIZE == 0);
    assert(end % PAGE_SIZE == 0);

    phys_addr_t phys_start = kernel_phys_base + (start - (ulong)_kernel_start);
    size_t size = end - start;
    pmm::free_memory_for_kernel(phys_start, size / PAGE_SIZE);
    #endif   
}

}

#ifdef __i386__
phys_addr_t phys_memory_limit      = 0x100000000; // 4GB, if PAE is not enabled, otherwise up to 16GB
const phys_addr_t MAX_TOTAL_MEMORY = 0x400000000; // 16GB
#define ARCH_LIMITS_PHYS_MEMORY
#else
phys_addr_t phys_memory_limit      = 0;
#endif

phys_addr_t temp_alloc_base     = 0;
phys_addr_t temp_alloc_size     = 0;
phys_addr_t temp_alloc_reserved = 0;
long temp_alloc_entry_id = 0;

pmm::Page::page_addr_t alloc_pages_from_temp_pool(size_t pages)
{
    size_t size_bytes = pages * PAGE_SIZE;
    if (temp_alloc_reserved + size_bytes > temp_alloc_size)
        assert(!"Not enough memory in the temp pool");

    Page::page_addr_t addr = temp_alloc_base + temp_alloc_reserved;
    temp_alloc_reserved += size_bytes;
    return addr;
}

phys_addr_t total_memory = 0;

void kernel::init_pmm(ptable_top_ptr_t kernel_pt_top)
{
    #ifdef __i386__
    if (use_pae)
        phys_memory_limit = 0;
    #endif

    auto region_last_addr = [&](long index) -> phys_addr_t {
        return memory_map[index].start + memory_map[index].size;
    };

    auto new_region_func = [&](long first_index, long last_index) -> void {
        phys_addr_t first_addr = memory_map[first_index].start;
        phys_addr_t last_addr  = region_last_addr(last_index);
        phys_addr_t size       = last_addr - first_addr;

        #ifdef ARCH_LIMITS_PHYS_MEMORY
        if (phys_memory_limit != 0) {
            if (first_addr >= phys_memory_limit)
                return;

            if (last_addr >= phys_memory_limit) {
                last_addr = phys_memory_limit;
                size      = last_addr - first_addr;
            }
        } else if (total_memory + size > MAX_TOTAL_MEMORY) {
            size              = MAX_TOTAL_MEMORY - total_memory;
            last_addr         = first_addr + size;
            phys_memory_limit = last_addr;
            serial_logger.printf(
                "Warning: Total physical memory exceeds 16GB, limiting to 16GB\n");
        }
        #endif

        serial_logger.printf("Setting up PMM region 0x%" PRIx64 " - 0x%" PRIx64 "\n",
                             static_cast<u64>(first_addr), static_cast<u64>(last_addr));

        if (size == 0)
            return;

        total_memory += size;

        // Calculate memory for the Page structs
        auto entries               = size / PAGE_SIZE + 2; // 2 reserved entries
        auto page_struct_page_size = (entries * sizeof(pmm::Page) + (PAGE_SIZE - 1)) & ~((phys_addr_t)(PAGE_SIZE - 1));

        // Try and allocate pages from pool...
        long alloc_index = -1;
        for (long i = first_index; i <= last_index; ++i) {
            auto region = memory_map[i];
            #ifdef ARCH_LIMITS_PHYS_MEMORY
            if (phys_memory_limit != 0 and region.start >= phys_memory_limit)
                break;
            #endif

            if (i == temp_alloc_entry_id)
                continue;

            #ifdef ARCH_LIMITS_PHYS_MEMORY        
            if (region.type == MemoryRegionType::Usable and (region.size >= page_struct_page_size) and
                (phys_memory_limit == 0 or
                 (region.start + page_struct_page_size <= phys_memory_limit))) {
                alloc_index = i;
                break;
            }
            #else
            if (region.type == MemoryRegionType::Usable and region.size >= page_struct_page_size) {
                alloc_index = i;
                break;
            }
            #endif
        }

        phys_addr_t phys_addr = 0;
        if (alloc_index != -1) {
            phys_addr = memory_map[alloc_index].start;
        } else {
            // Allocate memory from the temp pool
            phys_addr = alloc_pages_from_temp_pool(page_struct_page_size / PAGE_SIZE);
        }

        #ifndef USE_DIRECT_MAP
        // Reserve virtual memory
        auto virt_addr =
            vmm::kernel_space_allocator.virtmem_alloc(page_struct_page_size / PAGE_SIZE);

        serial_logger.printf("Mapping page structs for region 0x%" PRIx64 " - 0x%" PRIx64
                             " at phys 0x%" PRIx64 " to virt %p\n",
                             static_cast<u64>(first_addr), static_cast<u64>(last_addr),
                             static_cast<u64>(phys_addr), virt_addr);

        Page_Table_Arguments args = {
            .readable           = true,
            .writeable          = true,
            .user_access        = false,
            .global             = true,
            .execution_disabled = true,
            .extra              = PAGING_FLAG_STRUCT_PAGE,
        };
        auto result = map_pages(kernel_pt_top, phys_addr, virt_addr, page_struct_page_size, args);
        if (result)
            panic("Couldn't map page structs, error %i\n", (int)result);
        #else
        auto virt_addr = (char *)paging::direct_map_location + phys_addr;
        serial_logger.printf("Page structs for region 0x%" PRIx64 " - 0x%" PRIx64
                             " at phys 0x%" PRIx64 " -> direct map virt %p\n",
                             static_cast<u64>(first_addr), static_cast<u64>(last_addr),
                             static_cast<u64>(phys_addr), virt_addr);
        #endif

        pmm::Page *pages        = (pmm::Page *)virt_addr;
        // Reserve first and last page
        pages[0].type           = pmm::Page::PageType::Reserved;
        pages[entries - 1].type = pmm::Page::PageType::Reserved;

        pages++;

        auto r = pmm::add_page_array(first_addr, entries - 2, pages);
        if (!r)
            panic("Failed to add region to PMM");

        for (long i = first_index; i <= last_index; ++i) {
            auto region = memory_map[i];
            #ifdef ARCH_LIMITS_PHYS_MEMORY
            if (phys_memory_limit != 0 and region.start >= phys_memory_limit)
                break;
            #endif

            if (region.type == MemoryRegionType::Usable) {
                if (i == temp_alloc_entry_id) {
                    // Mark as allocated and continue
                    Page *p   = pages + (memory_map[i].start - first_addr) / PAGE_SIZE;
                    Page *end = p + memory_map[i].size / PAGE_SIZE;

                    p->type       = Page::PageType::Allocated;
                    p->flags      = 0;
                    p->l.refcount = 1;
                    p->l.owner    = nullptr; // Kernel memory

                    end[-1].type       = Page::PageType::Allocated;
                    end[-1].l.owner    = nullptr;
                    end[-1].flags      = 0;
                    end[-1].l.refcount = 1;

                    continue;
                }

                #ifdef ARCH_LIMITS_PHYS_MEMORY
                phys_addr_t length = (region.start + region.size > phys_memory_limit) and
                                     (phys_memory_limit != 0)
                                 ? phys_memory_limit - region.start
                                 : region.size;
                #else
                phys_addr_t length = region.size;
                #endif

                if (i == alloc_index) {
                    assert(memory_map[i].size >= page_struct_page_size);

                    auto occupied_pages = page_struct_page_size / PAGE_SIZE;
                    auto base_page_index =
                        (memory_map[i].start - first_addr) / PAGE_SIZE;
                    for (size_t j = base_page_index; j < base_page_index + occupied_pages; j++) {
                        pages[j].type       = Page::PageType::Allocated;
                        pages[j].l.owner    = nullptr;
                        pages[j].flags      = 0;
                        pages[j].l.refcount = 1;
                        pages[j].l.list     = {};
                    }

                    if (length == page_struct_page_size)
                        continue;

                    auto free_index = base_page_index + occupied_pages;
                    auto end_index  = free_index + (length - page_struct_page_size) / PAGE_SIZE;

                    // Mark end page as reserved so it doesn't get coalesced with uninitialized
                    // memory
                    pages[end_index].type = Page::PageType::Reserved;

                    Page *to_add_to_free                    = pages + free_index;
                    to_add_to_free->type                    = Page::PageType::PendingFree;
                    to_add_to_free->rcu_state.pages_to_free = end_index - free_index;
                    pmm::free_page(to_add_to_free);
                } else {
                    auto base_page_index =
                        (memory_map[i].start - first_addr) / PAGE_SIZE;
                    auto pages_count = length / PAGE_SIZE;

                    pages[base_page_index + pages_count].type = Page::PageType::Reserved;

                    pages[base_page_index].type                    = Page::PageType::PendingFree;
                    pages[base_page_index].rcu_state.pages_to_free = pages_count;
                    pmm::free_page(pages + base_page_index);
                }
            } else {
                auto base_page_index = (region.start - first_addr) / PAGE_SIZE;
                #ifdef ARCH_LIMITS_PHYS_MEMORY
                u64 last_addr    = (region.start + region.size > phys_memory_limit) and
                                        (phys_memory_limit != 0)
                                       ? phys_memory_limit
                                       : region.start + region.size;
                #else
                u64 last_addr    = region.start + region.size;
                #endif
                auto pages_count = (last_addr - region.start) / PAGE_SIZE;

                for (size_t j = base_page_index; j < base_page_index + pages_count; j++) {
                    pages[j].type       = pmm::Page::PageType::Allocated;
                    pages[j].l.owner    = nullptr;
                    pages[j].flags      = 0;
                    pages[j].l.refcount = 1;
                    pages[j].l.list     = {};
                }
            }
        }
    };

    auto split_into_regions = [&](long first_index, long last_index) -> void {
        phys_addr_t current_addr = memory_map[first_index].start;
        u64 end_addr = memory_map[last_index].start + memory_map[last_index].size;
        auto current_index = first_index;

        while (current_addr < end_addr) {
            PMMRegion *region = PMMRegion::get(current_addr);
            assert(region);

            u64 final_addr = region->start + region->size_bytes;
            while (current_index != last_index and
                   memory_map[current_index + 1].start <= current_addr) {
                current_index++;
            }
            auto i = current_index;

            while (i <= last_index and
                   (final_addr == 0 or memory_map[i].start < final_addr)) {
                i++;
            }
            assert(i > current_index);
            auto last_index = i - 1;

            auto saved_first = memory_map[current_index];
            auto saved_last  = memory_map[last_index];

            if (current_addr > memory_map[current_index].start) {
                phys_addr_t diff = current_addr - memory_map[current_index].start;
                assert(diff < memory_map[current_index].size);
                memory_map[current_index].size -= diff;
                memory_map[current_index].start = current_addr;
            }
            if (final_addr != 0 and
                memory_map[last_index].start + memory_map[last_index].size >
                    final_addr) {
                phys_addr_t diff = memory_map[last_index].start + memory_map[last_index].size -
                                   final_addr;
                assert(diff > 0);
                memory_map[last_index].size -= diff;
            }

            phys_addr_t final_final_addr =
                memory_map[last_index].start + memory_map[last_index].size;
            assert(final_final_addr != 0);

            new_region_func(current_index, last_index);

            memory_map[current_index] = saved_first;
            memory_map[last_index]    = saved_last;

            current_addr  = final_final_addr;
            current_index = last_index;
        }
    };

    serial_logger.printf("Creating PMM regions\n");

    long first_index = -1;
    for (size_t i = 0; i < memory_map.size(); ++i) {
        auto type = memory_map[i].type;
        if (region_is_usable_ram(type)) {
            if (first_index == -1) {
                first_index = i;
            } else if (region_last_addr(i - 1) < memory_map[i].start) {
                split_into_regions(first_index, i - 1);
                first_index = i;
            }

            if (i == (memory_map.size() - 1)) {
                split_into_regions(first_index, i);
            }
        } else if (first_index != -1) {
            split_into_regions(first_index, i - 1);
            first_index = -1;
        }
    }

    // Add temp region
    Page *temp_region_page = pmm::find_page(temp_alloc_base);
    assert(temp_region_page);
    auto reserved_count = temp_alloc_reserved / PAGE_SIZE;
    for (size_t i = 0; i < reserved_count;) {
        auto desc        = PageArrayDescriptor::find(temp_region_page + i);
        size_t first_idx = temp_region_page - desc->pages;
        size_t last_idx  = reserved_count - i + first_idx > desc->size ? desc->size - first_idx + i
                                                                       : reserved_count;
        for (; i < last_idx; ++i) {
            temp_region_page[i].type       = Page::PageType::Allocated;
            temp_region_page[i].l.owner    = nullptr;
            temp_region_page[i].flags      = 0;
            temp_region_page[i].l.refcount = 1;
        }
        if (i < reserved_count) {
            auto next = desc->next();
            assert(next);
            temp_region_page = next->pages;
        }
    }

    #ifdef __i386__
    phys_addr_t below_1g_region_end =
        memory_map[temp_alloc_entry_id].start + memory_map[temp_alloc_entry_id].size;

    if (phys_memory_limit != 0 and below_1g_region_end > phys_memory_limit)
        below_1g_region_end = phys_memory_limit;

    serial_logger.printf("Temp pool region: 0x%" PRIx64 " - 0x%" PRIx64 "\n",
                         static_cast<u64>(temp_alloc_base),
                         static_cast<u64>(temp_alloc_base + temp_alloc_size));
    assert(below_1g_region_end >= (temp_alloc_base + temp_alloc_size));
    phys_addr_t size = memory_map[temp_alloc_entry_id].size / PAGE_SIZE;
    #else
    phys_addr_t size  = temp_alloc_size / PAGE_SIZE;
    #endif
    assert(size >= reserved_count);
    auto free_region  = temp_region_page + reserved_count;
    free_region->type = Page::PageType::PendingFree;
    free_region->rcu_state.pages_to_free = size - reserved_count;

    pmm::free_page(free_region);
    pmm::pmm_fully_initialized = true;

    serial_logger.printf("PMM initialized!\n");
}
