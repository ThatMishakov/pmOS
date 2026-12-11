#pragma once
#include "arch_paging.hh"
#include "m68k_temp_mapper.hh"

namespace kernel::m68k::paging
{

class M68040PageTable final: public kernel::m68k::paging::Page_Table {
public:
    virtual void apply() override;

    virtual Page_Info get_page_mapping(void *virt_addr) const override;

    virtual void invalidate_tlb(void *page) override;
    virtual void invalidate_tlb(void *start, size_t size) override;
    virtual void tlb_flush_all() override;

    virtual void invalidate_range(kernel::paging::TLBShootdownContext &ctx, void *virt_addr, size_t size_bytes,
                                  bool free) override;

    static klib::shared_ptr<M68040PageTable> create_empty(unsigned flags = 0);
    virtual klib::shared_ptr<Page_Table> create_clone() override;
};

kresult_t m68040_unmap_page(kernel::paging::ptable_top_ptr_t page_table, kernel::paging::TLBShootdownContext &ctx, void *virt_addr, bool free);
kresult_t m68040_map_page(kernel::paging::ptable_top_ptr_t page_table, phys_addr_t phys_addr, void *virt_addr,
                   kernel::paging::Page_Table_Arguments arg);

void m68040_invalidate_range(kernel::paging::ptable_top_ptr_t page_table, kernel::paging::TLBShootdownContext &ctx, void *virt_addr, size_t size_bytes,
                                  bool free);

void m68040_apply_page_table(kernel::paging::ptable_top_ptr_t page_table);

void *m68040_temp_map(M68K_Temp_Mapper *mapper, kernel::paging::ptable_top_ptr_t phys_frame);
void m68040_return_temp_map(M68K_Temp_Mapper *mapper, void *virt_addr);
void m68040_temp_mapper_init(M68K_Temp_Mapper *mapper, void *virt_addr, u32 kernel_ptable_top);

} // namespace kernel::m68k::paging