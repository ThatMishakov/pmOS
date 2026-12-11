#include "arch_paging.hh"
#include <cpu.hh>
#include <pmos/containers/map.hh>
#include "m68030.hh"
#include "m68040.hh"
#include <asm.hh>
#include "m68k_temp_mapper.hh"

kernel::m68k::paging::M68K_Temp_Mapper kernel::m68k::paging::temp_mapper;

void kernel::paging::invalidate_tlb_kernel(void *addr)
{   
    switch (kernel::m68k::cpu_kind) {
    case kernel::m68k::CpuKind::M68020:
    case kernel::m68k::CpuKind::M68030:
        flush_m68030(addr);
        break;
    case kernel::m68k::CpuKind::M68040:
    case kernel::m68k::CpuKind::M68060:
        flush_m68040(addr);
        break;
    default:
        assert(false);
    }
}

void kernel::paging::invalidate_tlb_kernel(void *addr, size_t size)
{
    switch (kernel::m68k::cpu_kind) {
    case kernel::m68k::CpuKind::M68020:
    case kernel::m68k::CpuKind::M68030:
        for (phys_addr_t i = 0; i < size; i += PAGE_SIZE)
            flush_m68030((void *)((char *)addr + i));
        break;
    case kernel::m68k::CpuKind::M68040:
    case kernel::m68k::CpuKind::M68060:
        for (phys_addr_t i = 0; i < size; i += PAGE_SIZE)
            flush_m68040((void *)((char *)addr + i));
        break;
    default:
        assert(false);
    }
}

void kernel::paging::arch_tlb_flush_begin(bool for_kernel)
{
    switch (kernel::m68k::cpu_kind) {
    case kernel::m68k::CpuKind::M68040:
    case kernel::m68k::CpuKind::M68060:
        if (!for_kernel)
            break;
        set_dfc(5);
        break;
    default:
        break;
    }
}

void kernel::paging::arch_tlb_finalize(bool for_kernel)
{
    switch (kernel::m68k::cpu_kind) {
    case kernel::m68k::CpuKind::M68020:
    case kernel::m68k::CpuKind::M68030:
        flush_i_d();
        break;
    case kernel::m68k::CpuKind::M68040:
    case kernel::m68k::CpuKind::M68060:
        if (!for_kernel)
            break;
        set_dfc(1);
        break;
    default:
        assert(false);
    }
}

namespace {

pmos::containers::map<u64, klib::weak_ptr<kernel::m68k::paging::Page_Table>> global_page_tables;
Spinlock page_table_index_lock;

}

klib::shared_ptr<kernel::m68k::paging::Page_Table> kernel::m68k::paging::Page_Table::get_page_table(u64 id)
{
    Auto_Lock_Scope scope_lock(page_table_index_lock);
    auto it = global_page_tables.find(id);
    if (it == global_page_tables.end())
        return nullptr;
    return it->second.lock();
}

result_t kernel::m68k::paging::Page_Table::insert_global_page_tables(klib::shared_ptr<Page_Table> table)
{
    Auto_Lock_Scope local_lock(page_table_index_lock);
    auto ret = global_page_tables.insert_noexcept({table->id, table});
    if (ret.first == global_page_tables.end())
        return -ENOMEM;

    return 0;
}

kernel::paging::Temp_Mapper *kernel::m68k::paging::get_temp_temp_mapper(void *addr, u32 kernel_cr3)
{
    temp_mapper = kernel::m68k::paging::M68K_Temp_Mapper(addr, kernel_cr3);
    return &temp_mapper;
}

void *kernel::m68k::paging::M68K_Temp_Mapper::kern_map(phys_addr_t phys_frame)
{
    switch (kernel::m68k::cpu_kind) {
    case kernel::m68k::CpuKind::M68020:
    case kernel::m68k::CpuKind::M68030:
        return m68k::paging::m68030_temp_map(this, phys_frame);
    case kernel::m68k::CpuKind::M68040:
    case kernel::m68k::CpuKind::M68060:
        return m68k::paging::m68040_temp_map(this, phys_frame);
    default:
        assert(false);
    }

    return nullptr;
}

void kernel::m68k::paging::M68K_Temp_Mapper::return_map(void * addr)
{
    switch (kernel::m68k::cpu_kind) {
    case kernel::m68k::CpuKind::M68020:
    case kernel::m68k::CpuKind::M68030:
        m68k::paging::m68030_return_temp_map(this, addr);
        break;
    case kernel::m68k::CpuKind::M68040:
    case kernel::m68k::CpuKind::M68060:
        m68k::paging::m68040_return_temp_map(this, addr);
        break;
    default:
        assert(false);
    }
}

kernel::m68k::paging::M68K_Temp_Mapper::M68K_Temp_Mapper(void *virt_addr, u32 kernel_ptable_top)
{
    switch (kernel::m68k::cpu_kind) {
    case kernel::m68k::CpuKind::M68020:
    case kernel::m68k::CpuKind::M68030:
        m68k::paging::m68030_temp_mapper_init(this, virt_addr, kernel_ptable_top);
        break;
    case kernel::m68k::CpuKind::M68040:
    case kernel::m68k::CpuKind::M68060:
        m68k::paging::m68040_temp_mapper_init(this, virt_addr, kernel_ptable_top);
        break;
    default:
        assert(false);
    }
}

phys_addr_t kernel::paging::arch_phys_addr_limit()
{
    return 0;
}

klib::shared_ptr<kernel::m68k::paging::Page_Table> kernel::m68k::paging::Page_Table::create_empty(unsigned flags)
{
    switch (kernel::m68k::cpu_kind) {
    case kernel::m68k::CpuKind::M68020:
    case kernel::m68k::CpuKind::M68030:
        return m68k::paging::M68030PageTable::create_empty(flags);
    case kernel::m68k::CpuKind::M68040:
    case kernel::m68k::CpuKind::M68060:
        return m68k::paging::M68040PageTable::create_empty(flags);
    default:
        assert(false);
    };

    return {};
}

kresult_t kernel::m68k::paging::Page_Table::map(phys_addr_t page_addr, void *virt_addr, Page_Table_Arguments arg)
{
    switch (kernel::m68k::cpu_kind) {
    case kernel::m68k::CpuKind::M68020:
    case kernel::m68k::CpuKind::M68030:
        return m68k::paging::m68030_map_page(table_root, page_addr, virt_addr, arg);
    case kernel::m68k::CpuKind::M68040:
    case kernel::m68k::CpuKind::M68060:
        return m68k::paging::m68040_map_page(table_root, page_addr, virt_addr, arg);
    default:
        assert(false);
    }

    return -ENOSYS;
}

void *kernel::m68k::paging::Page_Table::user_addr_max() const
{
    return 0;
}

namespace kernel::paging {

kresult_t map_kernel_page(phys_addr_t phys_addr, void *virt_addr, Page_Table_Arguments arg)
{
    switch (kernel::m68k::cpu_kind) {
    case kernel::m68k::CpuKind::M68020:
    case kernel::m68k::CpuKind::M68030:
        return m68k::paging::m68030_map_page(m68k::paging::kernel_page_table, phys_addr, virt_addr, arg);
    case kernel::m68k::CpuKind::M68040:
    case kernel::m68k::CpuKind::M68060:
        return m68k::paging::m68040_map_page(m68k::paging::kernel_page_table, phys_addr, virt_addr, arg);
    default:
        assert(false);
    }

    return -ENOSYS;
}

kresult_t unmap_kernel_page(kernel::paging::TLBShootdownContext &ctx, void *virt_addr, bool free)
{
    switch (kernel::m68k::cpu_kind) {
    case kernel::m68k::CpuKind::M68020:
    case kernel::m68k::CpuKind::M68030:
        return m68k::paging::m68030_unmap_page(m68k::paging::kernel_page_table, ctx, virt_addr, free);
    case kernel::m68k::CpuKind::M68040:
    case kernel::m68k::CpuKind::M68060:
        return m68k::paging::m68040_unmap_page(m68k::paging::kernel_page_table, ctx, virt_addr, free);
    default:
        assert(false);
    }

    return -ENOSYS;
}

kresult_t map_page(ptable_top_ptr_t page_table, phys_addr_t phys_addr, void *virt_addr,
                   Page_Table_Arguments arg)
{
    switch (kernel::m68k::cpu_kind) {
    case kernel::m68k::CpuKind::M68020:
    case kernel::m68k::CpuKind::M68030:
        return m68k::paging::m68030_map_page(page_table, phys_addr, virt_addr, arg);
    case kernel::m68k::CpuKind::M68040:
    case kernel::m68k::CpuKind::M68060:
        return m68k::paging::m68040_map_page(page_table, phys_addr, virt_addr, arg);
    default:
        assert(false);
    }

    return -ENOSYS;
}

kresult_t map_pages(ptable_top_ptr_t page_table, phys_addr_t phys_addr, void *virt_addr, size_t size,
                    kernel::paging::Page_Table_Arguments arg)
{
    for (phys_addr_t i = 0; i < size; i += PAGE_SIZE) {
        phys_addr_t current_phys_addr = phys_addr + i;
        void *current_virt_addr = (void *)((char *)virt_addr + i);
        auto result = map_page(page_table, current_phys_addr, current_virt_addr, arg);
        if (result)
            return result;
    }
    return 0;
}

kresult_t map_kernel_pages(phys_addr_t phys_addr, void *virt_addr, size_t size, Page_Table_Arguments arg)
{
    switch (kernel::m68k::cpu_kind) {
    case kernel::m68k::CpuKind::M68020:
    case kernel::m68k::CpuKind::M68030:
        return map_pages(kernel::m68k::paging::kernel_page_table, phys_addr, virt_addr, size, arg);
    case kernel::m68k::CpuKind::M68040:
    case kernel::m68k::CpuKind::M68060:
        return map_pages(kernel::m68k::paging::kernel_page_table, phys_addr, virt_addr, size, arg);
    default:
        assert(false);
    }

    return -ENOSYS;
}

bool arch_tlb_dont_ipi()
{
    // There is no SMP support for m68k
    return true;
}

void flush_tlb_kernel()
{
    switch (kernel::m68k::cpu_kind) {
    case kernel::m68k::CpuKind::M68020:
    case kernel::m68k::CpuKind::M68030:
        flush_tlb();
        break;
    case kernel::m68k::CpuKind::M68040:
    case kernel::m68k::CpuKind::M68060:
        m68040_flush_tlb();
        break;
    default:
        assert(false);
    }
}

void apply_page_table(ptable_top_ptr_t page_table)
{
    m68k::paging::kernel_page_table = page_table;

    set_sfc(1);
    set_dfc(1);

    switch (kernel::m68k::cpu_kind) {
    case kernel::m68k::CpuKind::M68020:
    case kernel::m68k::CpuKind::M68030:
        m68k::paging::m68030_apply_page_table(page_table);
        flush_tlb_kernel();
        flush_i_d();
        break;
    case kernel::m68k::CpuKind::M68040:
    case kernel::m68k::CpuKind::M68060:
        m68k::paging::m68040_apply_page_table(page_table);
        flush_tlb_kernel();
        break;
    default:
        assert(false);
    }
}

} // namespace kernel::paging

u32 kernel::m68k::paging::kernel_page_table = -1;
