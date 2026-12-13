#include "m68040.hh"
#include <pmos/utility/scope_guard.hh>
#include <algorithm>
#include <asm.hh>
#include <memory/pmm.hh>
#include <memory/paging.hh>
#include <errno.h>

using namespace kernel;
using namespace kernel::paging;

static constexpr u32 TABLE_MASK = 0xffffff80;
static constexpr u32 PAGE_MASK = 0xfffff000; // 4KB mask

constexpr u32 PDT_TYPE_MASK = 0x3;
constexpr u32 PDT_TYPE_INVALID = 0x0;
constexpr u32 PDT_TYPE_RESIDENT = 0x3;
constexpr u32 WRITE_PROTECTED = 1 << 2;
constexpr u32 MODIFIED = 1 << 4;

constexpr u32 CM_MASK = 0x3 << 5;
constexpr u32 CM_CACHEABLE_WT = 0x0 << 5;
constexpr u32 CM_CACHEABLE_WB = 0x1 << 5;
constexpr u32 CM_NC_SERIALIZED = 0x2 << 5;
constexpr u32 CM_NC_UNSERIALIZED = 0x3 << 5;

constexpr u32 SUPERVISOR_PROTECTED = 1 << 7;
constexpr u32 GLOBAL = 1 << 10;

// TODO: Support 8KB pages?

namespace {

constexpr u32 ALLOC_FAILURE = 0xffffffff;

// TODO
u32 alloc_page_dir()
{
    auto phys = pmm::get_memory_for_kernel(1);
    if (pmm::alloc_failure(phys))
        return ALLOC_FAILURE;

    clear_page(phys);
    return phys;
}
u32 alloc_leaf_pt()
{
    auto phys = pmm::get_memory_for_kernel(1);
    if (pmm::alloc_failure(phys))
        return ALLOC_FAILURE;

    clear_page(phys);
    return phys;
}

void free_page_dir(u32 phys_addr)
{
    pmm::free_memory_for_kernel(phys_addr, 1);
}
void free_leaf_pt(u32 phys_addr)
{
    pmm::free_memory_for_kernel(phys_addr, 1);
}

constexpr bool alloc_failure(u32 phys_addr)
{
    return phys_addr == ALLOC_FAILURE;
}

u32 cache_bits(kernel::paging::Page_Table_Arguments arg)
{
    switch (arg.cache_policy) {
    case kernel::paging::Memory_Type::Normal:
        return CM_CACHEABLE_WB;
    case kernel::paging::Memory_Type::Framebuffer:
        return CM_CACHEABLE_WT;
    case kernel::paging::Memory_Type::IORelaxed:
        return CM_NC_UNSERIALIZED;
    case kernel::paging::Memory_Type::MemoryNoCache:
    case kernel::paging::Memory_Type::IONoCache:
    case kernel::paging::Memory_Type::IOPosted:
        return CM_NC_SERIALIZED;
    }

    assert(false && "Invalid cache policy");
    return 0;
}

kernel::paging::Memory_Type cache_policy(u32 cm_bits)
{
    switch (cm_bits & CM_MASK) {
    case CM_CACHEABLE_WB:
        return kernel::paging::Memory_Type::Normal;
    case CM_CACHEABLE_WT:
        return kernel::paging::Memory_Type::Framebuffer;
    case CM_NC_SERIALIZED:
        return kernel::paging::Memory_Type::IONoCache;
    case CM_NC_UNSERIALIZED:
        return kernel::paging::Memory_Type::IORelaxed;
    default:
        assert(false && "Invalid cache policy");
        return kernel::paging::Memory_Type::Normal;
    }
}

u32 user_bits(kernel::paging::Page_Table_Arguments arg)
{
    auto bit = arg.extra & 0x01;
    return bit << 11;
}

u8 user_bits_to_extra(u32 bits)
{
    return (bits >> 11) & 0x01;
}

} // namespace

namespace kernel::m68k::paging
{

kresult_t m68040_map_page(kernel::paging::ptable_top_ptr_t page_table, phys_addr_t phys_addr, void *virt_addr,
                kernel::paging::Page_Table_Arguments arg)
{
    assert(!(phys_addr & ~PAGE_MASK));
    assert(!(reinterpret_cast<uintptr_t>(virt_addr) & ~PAGE_MASK));

    uintptr_t virt = reinterpret_cast<uintptr_t>(virt_addr);

    kernel::paging::Temp_Mapper_Obj<u32> mapper(kernel::paging::request_temp_mapper());
    auto top_idx = (virt >> 25) & 0x7f;
    auto mid_idx = (virt >> 18) & 0x7f;
    auto low_idx = page_order == 12 ?
        (virt >> 12) & 0x3f : // 4KB pages
        (virt >> 13) & 0x1f; // 8KB pages

    auto top = mapper.map_misaligned(page_table);
    auto top_entry = __atomic_load_n(top + top_idx, __ATOMIC_RELAXED);
    if ((top_entry & PDT_TYPE_MASK) == PDT_TYPE_INVALID) {
        auto new_table = alloc_page_dir();
        if (alloc_failure(new_table))
            return -ENOMEM;

        m68040_cpushp_dc(new_table);

        top_entry = new_table | PDT_TYPE_RESIDENT;
        __atomic_store_n(top + top_idx, top_entry, __ATOMIC_RELEASE);
        m68040_cpushl_dc(page_table + top_idx * sizeof(u32));
    }

    auto mid_phys = top_entry & TABLE_MASK;
    auto mid = mapper.map_misaligned(mid_phys);
    auto mid_entry = __atomic_load_n(mid + mid_idx, __ATOMIC_RELAXED);
    if ((mid_entry & PDT_TYPE_MASK) == PDT_TYPE_INVALID) {
        auto new_low = alloc_leaf_pt();
        if (alloc_failure(new_low))
            return -ENOMEM;

        m68040_cpushp_dc(new_low);

        mid_entry = new_low | PDT_TYPE_RESIDENT;
        __atomic_store_n(mid + mid_idx, mid_entry, __ATOMIC_RELEASE);
        m68040_cpushl_dc(mid_phys + mid_idx * sizeof(u32));
    }

    auto low_phys = mid_entry & TABLE_MASK;
    auto low = mapper.map_misaligned(low_phys);
    auto low_entry = __atomic_load_n(low + low_idx, __ATOMIC_RELAXED);
    if ((low_entry & PDT_TYPE_MASK) == PDT_TYPE_RESIDENT) {
        return -EEXIST;
    }

    low_entry = phys_addr | PDT_TYPE_RESIDENT;
    low_entry |= cache_bits(arg);
    low_entry |= user_bits(arg);
    if (!arg.writeable)
        low_entry |= WRITE_PROTECTED;
    if (!arg.user_access)
        low_entry |= SUPERVISOR_PROTECTED;
    if (arg.global)
        low_entry |= GLOBAL;

    __atomic_store_n(low + low_idx, low_entry, __ATOMIC_RELEASE);
    m68040_cpushl_dc(low_phys + low_idx * sizeof(u32));

    return 0;
}

kresult_t m68040_unmap_page(kernel::paging::ptable_top_ptr_t page_table, kernel::paging::TLBShootdownContext &ctx, void *virt_addr, bool free)
{
    assert(!(reinterpret_cast<uintptr_t>(virt_addr) & ~PAGE_MASK));

    uintptr_t virt = reinterpret_cast<uintptr_t>(virt_addr);

    kernel::paging::Temp_Mapper_Obj<u32> mapper(kernel::paging::request_temp_mapper());
    auto top_idx = (virt >> 25) & 0x7f;
    auto mid_idx = (virt >> 18) & 0x7f;
    auto low_idx = page_order == 12 ?
        (virt >> 12) & 0x3f : // 4KB pages
        (virt >> 13) & 0x1f; // 8KB pages

    auto top = mapper.map_misaligned(page_table);
    auto top_entry = __atomic_load_n(top + top_idx, __ATOMIC_RELAXED);
    if ((top_entry & PDT_TYPE_MASK) != PDT_TYPE_RESIDENT) {
        return -ENOENT;
    }

    auto mid_phys = top_entry & TABLE_MASK;
    auto mid = mapper.map_misaligned(mid_phys);
    auto mid_entry = __atomic_load_n(mid + mid_idx, __ATOMIC_RELAXED);
    if ((mid_entry & PDT_TYPE_MASK) != PDT_TYPE_RESIDENT) {
        return -ENOENT;
    }

    auto low_phys = mid_entry & TABLE_MASK;
    auto low = mapper.map_misaligned(low_phys);
    auto low_entry = __atomic_load_n(low + low_idx, __ATOMIC_RELAXED);
    if ((low_entry & PDT_TYPE_MASK) != PDT_TYPE_RESIDENT) {
        return -ENOENT;
    }

    __atomic_store_n(low + low_idx, 0, __ATOMIC_RELEASE);
    m68040_cpushl_dc(low_phys + low_idx * sizeof(u32));

    ctx.invalidate_page(virt_addr);

    if (free)
        pmm::free_memory_for_kernel(low_entry & PAGE_MASK, 1);

    return 0;
}

void *m68040_temp_map(M68K_Temp_Mapper *mapper, phys_addr_t phys_frame)
{
    constexpr u32 size = 16;
    for (unsigned i = mapper->min_index; i < mapper->start_index + size; ++i) {
        if (not (mapper->pt_mapped[i] & PDT_TYPE_MASK)) {
            u32 entry = 0;
            entry |= phys_frame & PAGE_MASK;
            entry |= PDT_TYPE_RESIDENT;
            
            __atomic_store_n(mapper->pt_mapped + i, entry, __ATOMIC_RELAXED);
            m68040_cpushl_dc(mapper->phys_start + i * sizeof(u32));
            mapper->min_index = i + 1;

            char *t = (char *)mapper->pt_mapped;
            t += (i - mapper->start_index) * PAGE_SIZE;
            
            return (void *)t;
        }
    }

    return nullptr;
}

static u32 temp_mapper_get_index(u32 addr) {
    if (page_order == 12)
        return (addr / PAGE_SIZE) % 64;
    else // 8KB pages
        return (addr / PAGE_SIZE) % 32;
}

void m68040_return_temp_map(M68K_Temp_Mapper *mapper, void *virt_addr)
{
    if (virt_addr == nullptr)
        return;

    u32 i = temp_mapper_get_index((u32)virt_addr);
    __atomic_store_n(mapper->pt_mapped + i, 0, __ATOMIC_RELAXED);
    m68040_cpushl_dc(mapper->phys_start + i * sizeof(u32));
    
    set_dfc(5);
    flush_m68040(virt_addr);
    set_dfc(1);

    if (i < mapper->min_index)
        mapper->min_index = i;
}

void m68040_temp_mapper_init(M68K_Temp_Mapper *mapper, void *virt_addr, u32 kernel_ptable_top)
{
    mapper->pt_mapped = (u32 *)virt_addr;
    auto start_index = temp_mapper_get_index((u32)virt_addr);
    mapper->start_index = start_index;
    mapper->min_index = start_index + 1;

    kernel::paging::Temp_Mapper_Obj<u32> m(kernel::paging::request_temp_mapper());
    auto top = m.map_misaligned(kernel_ptable_top);

    auto top_idx = ((ulong)virt_addr >> 25) & 0x7f;
    auto mid_idx = ((ulong)virt_addr >> 18) & 0x7f;

    auto top_entry = __atomic_load_n(top + top_idx, __ATOMIC_RELAXED);
    if ((top_entry & PDT_TYPE_MASK) == PDT_TYPE_INVALID) {
        auto new_table = alloc_page_dir();
        if (alloc_failure(new_table))
            panic("Failed to allocate memory for temp mapper");

        m68040_cpushp_dc(new_table);

        top_entry = new_table | PDT_TYPE_RESIDENT;
        __atomic_store_n(top + top_idx, top_entry, __ATOMIC_RELEASE);
        m68040_cpushl_dc(kernel_ptable_top + top_idx * sizeof(u32));
    }

    auto mid_phys = top_entry & TABLE_MASK;
    auto mid = m.map_misaligned(mid_phys);
    auto mid_entry = __atomic_load_n(mid + mid_idx, __ATOMIC_RELAXED);
    if ((mid_entry & PDT_TYPE_MASK) == PDT_TYPE_INVALID) {
        auto new_low = alloc_leaf_pt();
        if (alloc_failure(new_low))
            panic("Failed to allocate memory for temp mapper");

        m68040_cpushp_dc(new_low);

        mid_entry = new_low | PDT_TYPE_RESIDENT;
        __atomic_store_n(mid + mid_idx, mid_entry, __ATOMIC_RELEASE);
        m68040_cpushl_dc(mid_phys + mid_idx * sizeof(u32));
    }

    auto table_phys = mid_entry & TABLE_MASK;
    auto table = m.map_misaligned(table_phys);

    auto entry = table_phys | PDT_TYPE_RESIDENT;
    __atomic_store_n(table + start_index, entry, __ATOMIC_RELAXED);
    m68040_cpushl_dc(table_phys + start_index * sizeof(u32));

    mapper->phys_start = table_phys;
}

void m68040_apply_page_table(phys_addr_t page_table)
{
    asm volatile(
        ".chip 68040\n\t"
        "movec %0, %%srp\n\t"
        ".chip 68k"
        :
        : "r"(page_table)
        : "memory"
    );

    set_dfc(5);
    m68040_flush_tlb();
    set_dfc(1);
}

void m68040_apply_user(u32 table_root)
{
    asm volatile(
        ".chip 68040\n\t"
        "movec %0, %%urp\n\t"
        ".chip 68k"
        :
        : "r"(table_root)
        : "memory"
    );

    m68040_flush_non_global();
}

void m68040_invalidate_range(kernel::paging::ptable_top_ptr_t page_table, kernel::paging::TLBShootdownContext &ctx, void *virt_addr, size_t size_bytes,
                                  bool free)
{
    const u32 page_size = 1u << page_order;
    const u32 page_mask = ~(page_size - 1);
    const u32 low_entries = 1u << (18 - page_order);

    assert(!(reinterpret_cast<uintptr_t>(virt_addr) & ~page_mask));
    assert(!(size_bytes & ~page_mask));

    if (size_bytes == 0)
        return;

    const u64 start = reinterpret_cast<uintptr_t>(virt_addr);
    const u64 end = start + size_bytes;

    const u32 first_top = start >> 25;
    const u32 last_top = (end - 1) >> 25;

    kernel::paging::Temp_Mapper_Obj<u32> top_mapper(kernel::paging::request_temp_mapper());
    kernel::paging::Temp_Mapper_Obj<u32> mid_mapper(kernel::paging::request_temp_mapper());
    kernel::paging::Temp_Mapper_Obj<u32> low_mapper(kernel::paging::request_temp_mapper());

    auto top = top_mapper.map_misaligned(page_table);

    for (u32 top_idx = first_top; top_idx <= last_top; ++top_idx) {
        auto top_entry = __atomic_load_n(top + top_idx, __ATOMIC_RELAXED);
        if ((top_entry & PDT_TYPE_MASK) != PDT_TYPE_RESIDENT)
            continue;

        auto mid_phys = top_entry & TABLE_MASK;
        auto mid = mid_mapper.map_misaligned(mid_phys);

        const u64 top_base = u64(top_idx) << 25;
        const u64 top_end = top_base + (1ULL << 25);
        const u64 mid_start_addr = start > top_base ? start : top_base;
        const u64 mid_end_addr = end < top_end ? end : top_end;

        const u32 first_mid = (mid_start_addr >> 18) & 0x7f;
        const u32 last_mid = ((mid_end_addr - 1) >> 18) & 0x7f;

        for (u32 mid_idx = first_mid; mid_idx <= last_mid; ++mid_idx) {
            auto mid_entry = __atomic_load_n(mid + mid_idx, __ATOMIC_RELAXED);
            if ((mid_entry & PDT_TYPE_MASK) != PDT_TYPE_RESIDENT)
                continue;

            auto low_phys = mid_entry & TABLE_MASK;
            auto low = low_mapper.map_misaligned(low_phys);

            const u64 mid_base = top_base | (u64(mid_idx) << 18);
            const u64 mid_end = mid_base + (1ULL << 18);
            const u64 low_start_addr = start > mid_base ? start : mid_base;
            const u64 low_end_addr = end < mid_end ? end : mid_end;

            const u32 first_low = (low_start_addr >> page_order) & (low_entries - 1);
            const u32 last_low = ((low_end_addr - 1) >> page_order) & (low_entries - 1);

            for (u32 low_idx = first_low; low_idx <= last_low; ++low_idx) {
                auto low_entry = __atomic_load_n(low + low_idx, __ATOMIC_RELAXED);
                if ((low_entry & PDT_TYPE_MASK) != PDT_TYPE_RESIDENT)
                    continue;

                __atomic_store_n(low + low_idx, 0, __ATOMIC_RELEASE);
                m68040_cpushl_dc(low_phys + low_idx * sizeof(u32));

                ctx.invalidate_page(reinterpret_cast<void *>(
                    static_cast<uintptr_t>(mid_base | (u64(low_idx) << page_order))));
                if (free)
                    pmm::free_memory_for_kernel(low_entry & page_mask, 1);
            }
        }
    }
}

kresult_t m68040_init(u32 &table_root)
{
    assert(table_root == (u32)-1);

    auto phys = alloc_page_dir();
    if (alloc_failure(phys))
        return -ENOMEM;
    m68040_cpushp_dc(phys);

    table_root = phys;
    return 0;
}

void m68040_free_root(u32 table_root)
{
    assert(table_root != (u32)-1);

    free_page_dir(table_root);
}

kernel::paging::Page_Info m68040_get_page_mapping(kernel::paging::ptable_top_ptr_t table_root, void *virt_addr)
{
    assert(!(reinterpret_cast<uintptr_t>(virt_addr) & ~PAGE_MASK));

    uintptr_t virt = reinterpret_cast<uintptr_t>(virt_addr);

    kernel::paging::Temp_Mapper_Obj<u32> mapper(kernel::paging::request_temp_mapper());
    auto top_idx = (virt >> 25) & 0x7f;
    auto mid_idx = (virt >> 18) & 0x7f;
    auto low_idx = page_order == 12 ?
        (virt >> 12) & 0x3f : // 4KB pages
        (virt >> 13) & 0x1f; // 8KB pages

    auto top = mapper.map_misaligned(table_root);
    auto top_entry = __atomic_load_n(top + top_idx, __ATOMIC_RELAXED);
    if ((top_entry & PDT_TYPE_MASK) != PDT_TYPE_RESIDENT) {
        return {};
    }

    auto mid_phys = top_entry & TABLE_MASK;
    auto mid = mapper.map_misaligned(mid_phys);
    auto mid_entry = __atomic_load_n(mid + mid_idx, __ATOMIC_RELAXED);
    if ((mid_entry & PDT_TYPE_MASK) != PDT_TYPE_RESIDENT) {
        return {};
    }

    auto low_phys = mid_entry & TABLE_MASK;
    auto low = mapper.map_misaligned(low_phys);
    auto low_entry = __atomic_load_n(low + low_idx, __ATOMIC_RELAXED);
    if ((low_entry & PDT_TYPE_MASK) != PDT_TYPE_RESIDENT) {
        return {};
    }

    kernel::paging::Page_Info info{};
    info.is_allocated = true;
    info.readable = true;
    info.executable = true; // TODO?
    info.page_addr = low_entry & PAGE_MASK;
    info.writeable = !(low_entry & WRITE_PROTECTED);
    info.user_access = !(low_entry & SUPERVISOR_PROTECTED);
    // info.global = !!(low_entry & GLOBAL);
    info.dirty = !!(low_entry & MODIFIED);
    info.cache_policy = cache_policy(low_entry);
    info.flags = user_bits_to_extra(low_entry);
    return info;
}

void m68040_free_user_pages(u32 table_root)
{
    assert(table_root != (u32)-1);

    kernel::paging::Temp_Mapper_Obj<u32> top_mapper(kernel::paging::request_temp_mapper());
    kernel::paging::Temp_Mapper_Obj<u32> mid_mapper(kernel::paging::request_temp_mapper());
    
    auto top = top_mapper.map_misaligned(table_root);
    for (u32 top_idx = 0; top_idx < 128; ++top_idx) {
        auto top_entry = __atomic_load_n(top + top_idx, __ATOMIC_RELAXED);
        if ((top_entry & PDT_TYPE_MASK) == PDT_TYPE_INVALID)
            continue;
        __atomic_store_n(top + top_idx, 0, __ATOMIC_RELEASE);

        auto mid_phys = top_entry & TABLE_MASK;
        auto mid = mid_mapper.map_misaligned(mid_phys);

        for (u32 mid_idx = 0; mid_idx < 128; ++mid_idx) {
            auto mid_entry = __atomic_load_n(mid + mid_idx, __ATOMIC_RELAXED);
            if ((mid_entry & PDT_TYPE_MASK) == PDT_TYPE_INVALID)
                continue;

            auto low_phys = mid_entry & TABLE_MASK;
            free_leaf_pt(low_phys);
        }

        free_page_dir(mid_phys);
    }
    m68040_cpushp_dc(table_root);
}

} // namespace kernel::m68k::paging
