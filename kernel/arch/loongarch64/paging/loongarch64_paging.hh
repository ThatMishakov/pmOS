#pragma once
#include <memory/paging_defs.hh>
#include <types.hh>

namespace kernel::loongarch64::paging
{

constexpr u64 PAGE_VALID      = 0x01;
constexpr u64 PAGE_DIRTY      = 0x02;
constexpr u64 PAGE_USER_MASK  = 0x0c;
constexpr u64 PAGE_MAT_CC     = ((u64)1 << 4);
constexpr u64 PAGE_MAT_WUC    = ((u64)1 << 5);
constexpr u64 PAGE_MAT_MASK   = 0x30;
constexpr u64 PAGE_GLOBAL     = 0x40;
constexpr u64 PAGE_HUGE       = 0x40;
constexpr u64 PAGE_PRESENT    = 0x80;
constexpr u64 PAGE_WRITEABLE  = 0x0100;
constexpr u64 PAGE_NO_READ    = (1UL << 61);
constexpr u64 PAGE_NO_EXECUTE = (1UL << 62);
constexpr u64 PAGE_RPLV       = (1UL << 63);

constexpr unsigned PAGE_AVAILABLE_SHIFT = 9;
constexpr u64 PAGE_AVAILABLE_MASK       = (0x7 << 9);

constexpr u64 PAGE_ADDR_MASK = 0x1ffffffffffff000UL;

// This is programable, but just use tbe normel x86/risc-v style page tables
constexpr unsigned page_table_entries = 9;
constexpr unsigned page_idx_mask      = 0x1ff;
constexpr unsigned paging_l1_offset   = 12;
constexpr unsigned paging_l2_offset   = 21;
constexpr unsigned paging_l3_offset   = 30;
constexpr unsigned paging_l4_offset   = 39;

u64 loongarch_cache_bits(kernel::paging::Memory_Type);
kernel::paging::Memory_Type pte_cache_policy(u64);

bool pde_valid(u64 pde);

class LoongArch64_Page_Table
{
public:
    kresult_t init();

    /// Installs the page table
    void apply() noexcept;

    /// @brief Maximum address that the user space is allowed to use
    /// @return u64 the number, addresses before which are allowed for user
    /// space
    void *user_addr_max() const;

    /// Invalidate (return) the page table entry for the given virtual address.
    /// If free is set to true, the page is also returned to the page frame
    /// allocator
    /// @param virt_addr Virtual address of the page
    /// @param free Whether the page needs to be freed
    void invalidate(::kernel::paging::TLBShootdownContext&, void *virt_addr, bool free) noexcept;

    kresult_t map(u64 page_addr, void *virt_addr,
                          ::kernel::paging::Page_Table_Arguments arg);

    // Clears the TLB cache for the given page
    void invalidate_tlb(void *page);
    void invalidate_tlb(void *start, size_t size);
    void tlb_flush_all();

    kernel::paging::Page_Info get_page_mapping(void *virt_addr) const;

    void invalidate_range(::kernel::paging::TLBShootdownContext&, void *virt_addr, size_t size_bytes,
                                  bool free);

    ~LoongArch64_Page_Table();

    inline void arch_specific_shutdown_stuff(unsigned) {}

protected:
    void free_all_pages();
    inline void free_user_pages() { free_all_pages(); }

    LoongArch64_Page_Table() = default;

    static constexpr u64 PAGE_DIRECTORY_INITIALIZER = -1UL;

    u64 page_directory = PAGE_DIRECTORY_INITIALIZER;
    int flags          = 0;
};

/// Maps a page (kernel or user) to the specified location. The right page directory (low or
/// high) has to be supplied, depending on the priviledge level
kresult_t loongarch_map_page(u64 pt_top_phys, void *virt_addr, u64 phys_addr,
                             ::kernel::paging::Page_Table_Arguments arg);

/// Unmaps the page, freeing it as needed.
kresult_t loongarch_unmap_page(::kernel::paging::TLBShootdownContext&, u64 pt_top_phys, void *virt_addr,
                               bool free = false);

kernel::paging::Page_Info get_page_mapping(u64 page_table, void *virt_addr);

void set_dmws(bool override = false);

} // namespace kernel::loongarch64::paging

// // Generic functions to map and release pages in kernel, using the active page table
// kresult_t map_kernel_page(u64 phys_addr, void *virt_addr, ::kernel::paging::Page_Table_Arguments
// arg); kresult_t unmap_kernel_page(::kernel::paging:: &ctx, void *virt_addr);
