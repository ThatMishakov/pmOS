#include "arch_paging.hh"
#include <cpu.hh>
#include <pmos/containers/map.hh>
#include "m68030.hh"
#include "m68040.hh"
#include <asm.hh>
#include "m68k_temp_mapper.hh"
#include <errno.h>
#include <memory/paging.hh>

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

kresult_t kernel::m68k::paging::Page_Table::map(phys_addr_t page_addr, void *virt_addr, kernel::paging::Page_Table_Arguments arg)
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

void kernel::m68k::paging::Page_Table::invalidate_range(kernel::paging::TLBShootdownContext &ctx, void *virt_addr, size_t size_bytes,
                                  bool free)
{
    switch (kernel::m68k::cpu_kind) {
    case kernel::m68k::CpuKind::M68020:
    case kernel::m68k::CpuKind::M68030:
        m68030_invalidate_range(table_root, ctx, virt_addr, size_bytes, free);
        break;
    case kernel::m68k::CpuKind::M68040:
    case kernel::m68k::CpuKind::M68060:
        m68040_invalidate_range(table_root, ctx, virt_addr, size_bytes, free);
        break;
    default:
        assert(false);
    }
}

void *kernel::m68k::paging::Page_Table::user_addr_max() const
{
    return nullptr;
}

void kernel::m68k::paging::Page_Table::invalidate_tlb(void *page)
{
    switch (kernel::m68k::cpu_kind) {
    case kernel::m68k::CpuKind::M68020:
    case kernel::m68k::CpuKind::M68030:
        m68030_flush_user_page(page);
        break;
    case kernel::m68k::CpuKind::M68040:
    case kernel::m68k::CpuKind::M68060:
        flush_m68040(page);
        break;
    default:
        assert(false);
    }
}

void kernel::m68k::paging::Page_Table::invalidate_tlb(void *start, size_t size)
{
    switch (kernel::m68k::cpu_kind) {
    case kernel::m68k::CpuKind::M68020:
    case kernel::m68k::CpuKind::M68030:
        for (phys_addr_t i = 0; i < size; i += PAGE_SIZE)
            m68030_flush_user_page((void *)((char *)start + i));
        break;
    case kernel::m68k::CpuKind::M68040:
    case kernel::m68k::CpuKind::M68060:
        for (phys_addr_t i = 0; i < size; i += PAGE_SIZE)
            flush_m68040((void *)((char *)start + i));
        break;
    default:
        assert(false);
    }
}

void kernel::m68k::paging::Page_Table::tlb_flush_all()
{
    switch (kernel::m68k::cpu_kind) {
    case kernel::m68k::CpuKind::M68020:
    case kernel::m68k::CpuKind::M68030:
        m68030_flush_user_all();
        break;
    case kernel::m68k::CpuKind::M68040:
    case kernel::m68k::CpuKind::M68060:
        m68040_flush_non_global();
        break;
    default:
        assert(false);
    }
}

kresult_t kernel::m68k::paging::Page_Table::init()
{
    switch (kernel::m68k::cpu_kind) {
    case kernel::m68k::CpuKind::M68020:
    case kernel::m68k::CpuKind::M68030:
        return m68030_init(table_root);
    case kernel::m68k::CpuKind::M68040:
    case kernel::m68k::CpuKind::M68060:
        return m68040_init(table_root);
    default:
        assert(false);
    }

    return -ENOSYS;
}

void kernel::m68k::paging::Page_Table::apply()
{
    switch (kernel::m68k::cpu_kind) {
    case kernel::m68k::CpuKind::M68020:
    case kernel::m68k::CpuKind::M68030:
        m68030_apply_user(table_root);
        break;
    case kernel::m68k::CpuKind::M68040:
    case kernel::m68k::CpuKind::M68060:
        m68040_apply_user(table_root);
        break;
    default:
        assert(false);
    }
}

kernel::paging::Page_Info kernel::m68k::paging::Page_Table::get_page_mapping(void *virt_addr) const
{
    switch (kernel::m68k::cpu_kind) {
    case kernel::m68k::CpuKind::M68020:
    case kernel::m68k::CpuKind::M68030:
        return m68030_get_page_mapping(table_root, virt_addr);
    case kernel::m68k::CpuKind::M68040:
    case kernel::m68k::CpuKind::M68060:
        return m68040_get_page_mapping(table_root, virt_addr);
    default:
        assert(false);
    }

    return {};
}

kernel::m68k::paging::Page_Table::~Page_Table()
{
    if (table_root == (u32)-1)
        return;

    free_all_pages();

    switch (kernel::m68k::cpu_kind) {
    case kernel::m68k::CpuKind::M68020:
    case kernel::m68k::CpuKind::M68030:
        m68030_free_root(table_root);
        break;
    case kernel::m68k::CpuKind::M68040:
    case kernel::m68k::CpuKind::M68060:
        m68040_free_root(table_root);
        break;
    default:
        assert(false);
    }

    table_root = (u32)-1;
}

void kernel::m68k::paging::Page_Table::free_all_pages()
{
    switch (kernel::m68k::cpu_kind) {
    case kernel::m68k::CpuKind::M68020:
    case kernel::m68k::CpuKind::M68030:
        m68030_free_user_pages(table_root);
        break;
    case kernel::m68k::CpuKind::M68040:
    case kernel::m68k::CpuKind::M68060:
        m68040_free_user_pages(table_root);
        break;
    default:
        assert(false);
    }
}

namespace kernel::paging {

kresult_t map_kernel_page(phys_addr_t phys_addr, void *virt_addr, kernel::paging::Page_Table_Arguments arg)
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
                   kernel::paging::Page_Table_Arguments arg)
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

kresult_t map_kernel_pages(phys_addr_t phys_addr, void *virt_addr, size_t size, kernel::paging::Page_Table_Arguments arg)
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
