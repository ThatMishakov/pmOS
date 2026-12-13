#pragma once

#include <memory/paging_defs.hh>

namespace kernel::m68k::paging
{

class Page_Table: public kernel::paging::Is32BitOnlyArch
{
public:
    kresult_t init();
    void apply();

    kernel::paging::Page_Info get_page_mapping(void *virt_addr) const;

    void invalidate_tlb(void *page);
    void invalidate_tlb(void *start, size_t size);
    void tlb_flush_all();

    void *user_addr_max() const;

    [[nodiscard]] kresult_t map(phys_addr_t page_addr, void *virt_addr,
                                        kernel::paging::Page_Table_Arguments arg);

    void invalidate_range(kernel::paging::TLBShootdownContext &ctx, void *virt_addr, size_t size_bytes,
                                  bool free);

    inline void arch_specific_shutdown_stuff(unsigned) {}
private:
    void free_all_pages();

    u32 table_root = -1;
protected:
    ~Page_Table();
    inline void free_user_pages()
    {
        free_all_pages();
    }
};

extern u32 kernel_page_table;

} // namespace kernel::m68k::paging

namespace kernel::paging {

using Arch_Page_Table = kernel::m68k::paging::Page_Table;

// Generic functions to map and release pages in kernel, using the active page table
kresult_t map_kernel_page(phys_addr_t phys_addr, void *virt_addr, kernel::paging::Page_Table_Arguments arg);
kresult_t unmap_kernel_page(kernel::paging::TLBShootdownContext &ctx, void *virt_addr);

kresult_t map_page(kernel::paging::ptable_top_ptr_t page_table, phys_addr_t phys_addr, void *virt_addr,
                   kernel::paging::Page_Table_Arguments arg);

} // namespace kernel::paging
