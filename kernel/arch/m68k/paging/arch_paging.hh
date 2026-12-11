#pragma once

#include <memory/paging.hh>

namespace kernel::m68k::paging
{

class Page_Table : public kernel::paging::Page_Table
{
public:
    constexpr static bool is_32bit() { return true; }
    virtual void apply() = 0;

    static klib::shared_ptr<Page_Table> create_empty(unsigned flags = 0);
    virtual klib::shared_ptr<Page_Table> create_clone() = 0;

    static klib::shared_ptr<Page_Table> get_page_table(u64 id);

    virtual void *user_addr_max() const override;

    [[nodiscard]] virtual kresult_t map(phys_addr_t page_addr, void *virt_addr,
                                        Page_Table_Arguments arg) override;
protected:
    static result_t insert_global_page_tables(klib::shared_ptr<Page_Table> table);
    void takeout_global_page_tables();

    u32 table_root = -1;
};

extern u32 kernel_page_table;

} // namespace kernel::m68k::paging

namespace kernel::paging {

using Arch_Page_Table = kernel::m68k::paging::Page_Table;

// Generic functions to map and release pages in kernel, using the active page table
kresult_t map_kernel_page(phys_addr_t phys_addr, void *virt_addr, Page_Table_Arguments arg);
kresult_t unmap_kernel_page(kernel::paging::TLBShootdownContext &ctx, void *virt_addr);

kresult_t map_page(ptable_top_ptr_t page_table, phys_addr_t phys_addr, void *virt_addr,
                   Page_Table_Arguments arg);

} // namespace kernel::paging