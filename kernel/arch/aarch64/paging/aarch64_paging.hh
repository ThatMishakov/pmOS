#pragma once

#include <memory/paging_defs.hh>
#include <types.hh>

namespace kernel::aarch64::paging
{

class AArch64_Page_Table
{
public:
    kresult_t init();

    void *user_addr_max() const;

    void invalidate(::kernel::paging::TLBShootdownContext&, void *virt_addr, bool free) noexcept;

    kresult_t map(u64 page_addr, void *virt_addr,
                          ::kernel::paging::Page_Table_Arguments arg);

    void invalidate_tlb(void *page);
    void invalidate_tlb(void *start, size_t size);
    void tlb_flush_all();

    kernel::paging::Page_Info get_page_mapping(void *virt_addr) const;

    void invalidate_range(::kernel::paging::TLBShootdownContext&, void *virt_addr, size_t size_bytes,
                                  bool free);

    ~AArch64_Page_Table();

    void apply();

    phys_addr_t get_page_directory() const { return page_directory; }

    inline void arch_specific_shutdown_stuff(unsigned) {}
    
protected:
    void free_all_pages();
    inline void free_user_pages() { free_all_pages(); }

private:
    constexpr static u64 PAGE_DIRECTORY_INITIALIZER = -1UL;
    u64 page_directory = PAGE_DIRECTORY_INITIALIZER;
    unsigned flags = 0;
};

} // namespace kernel::aarch64::paging
