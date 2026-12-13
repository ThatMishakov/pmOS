/* Copyright (c) 2024, Mikhail Kovalev
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice,
 * this list of conditions and the following disclaimer.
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
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#pragma once
#include <memory/paging_defs.hh>
#include <types.hh>

namespace kernel::paging
{
class TLBShootdownContext;
}

namespace kernel::riscv64::paging
{

constexpr unsigned PBMT_PMA = 0x0;
constexpr unsigned PBMT_NC  = 0x1;
constexpr unsigned PBMT_IO  = 0x2;

struct RISCV64_PTE {
    bool valid : 1 = false; // Indicates if the PTE (page table entry) is valid.
                            // If not set, the other bits are ignored and can be
                            // used for other purposes by the OS

    bool readable : 1   = false; // RWE bits define permissions. Set to 0b000 they
    bool writeable : 1  = false; // are an indication that PTE points
    bool executable : 1 = false; // to a leaf PTE. Otherwise, if not a leaf
                                 // table has them, this is a huge page.

    bool user : 1 = false; // Specifies if the page is accessible by user mode
                           // Note: Risk-V requires the kernel to set the SUM
                           // bit in the sstatus register to allow accessing
                           // user mode pages while in kernel

    bool global : 1 = false; // If set, the page is global and survives
                             // TLB flushes. If the top level PTE has it set,
                             // the leaf entries are also treated as global.

    bool accessed : 1 = false; // Indicates that the page has been read, written
                               // or fetched since the bit was clear

    bool dirty : 1 = false; // Indicates that the page has been written since
                            // the bit was clear

    u8 available : 2 = 0; // Available for software use
                          // pmOS uses them to indicate the physical mapping
                          // pages and shared pages

    u64 ppn : 44 = 0; // Physical page number. Note: On x86, it starts
                      // at 12th bit, on RISC-V it's the 10th. Can be
                      // calculated by shifting the start of the physical
                      // address to the right by 12 bits

    u16 reserved : 7 = 0;     // Reserved for future use. Must be 0
    u8 pbmt : 2      = 0;     // Page-based memory type. 0 if unused
    bool napot : 1   = false; // Svnapot extension stuff. Must be zero if unused

    inline bool is_leaf() const noexcept { return readable or writeable or executable; }

    inline bool is_special() const noexcept { return available != 0; }

    /// Clears the entry, freeing the memory if needed
    void clear_auto();

    u64 into_u64() const;
    static RISCV64_PTE from_u64(u64 pte);
} __attribute__((packed, aligned(8)));

constexpr ulong RISCV_PAGE_VALID = 1 << 0;

// Active number of paging levels of the system, e.g. 4 for SV48.
inline u8 riscv64_paging_levels = 4;

// Flushes the given page from the TLB cache
// This is a pinpoint operation, and only takes care of the hart it is ran on.
// If the page could be used by other CPUs, an IPI needs to be sent...
void flush_page(void *virt_addr) noexcept;

// Prepares a leaf PT for a given virtual address. This function is used during
// temp mapper initialization.
ReturnStr<u64> prepare_leaf_pt_for(void *virt_addr, kernel::paging::Page_Table_Arguments arg,
                                   u64 pt_ptr);

// Maps a page to a given virtual address, using the available temporary maper.
// riscv64_paging_levels is used to determine the number of levels of the page
// table This function can allocate pages for leaf entries, if not already
// installed
kresult_t riscv_map_page(u64 pt_top_phys, void *virt_addr, u64 phys_addr,
                         kernel::paging::Page_Table_Arguments arg);

// Unmaps the page from the given virtual address, using the available temporary
// maper. If the page is not special, it's freed
kresult_t riscv_unmap_page(kernel::paging::TLBShootdownContext &ctx, u64 pt_top_phys, void *virt_addr);

// Gets the top level page table pointer for the current hart
u64 get_current_hart_pt() noexcept;

u64 get_idle_pt() noexcept;

// Calculates the index of the top page table for the given pointer
unsigned top_pt_index(const void *ptr);

// Checks if the page is mapped correctly, in the current context
bool page_mapped(const void *virt_addr, int intno);



/* final allow virtual functions optimizations */
class RISCV64_Page_Table
{
public:
    void init_captured(u64 root);
    kresult_t init();

    /// @brief Atomically add to the active_counter
    ///
    /// This function should atomically add the given integer to the
    /// active_counter variable This is typically done in scheduling on task
    /// switches, helping to track how many tasks are there to do TLB shootdowns
    /// @param i Integer to be added
    void atomic_active_sum(u64 i) noexcept;

    /// Installs the page table
    void apply() noexcept;

    /// Gets the root of the page table
    u64 get_root() const noexcept { return table_root; }

    /// @brief Maximum address that the user space is allowed to use
    /// @return u64 the number, addresses before which are allowed for user
    /// space
    void *user_addr_max() const;

    /// Invalidate (return) the page table entry for the given virtual address.
    /// If free is set to true, the page is also returned to the page frame
    /// allocator
    /// @param virt_addr Virtual address of the page
    /// @param free Whether the page needs to be freed
    void invalidate(kernel::paging::TLBShootdownContext &ctx, void *virt_addr, bool free) noexcept;

    /// Checks if the page is mapped
    bool is_mapped(void *virt_addr) const noexcept;

    kernel::paging::Page_Info get_page_mapping(void *virt_addr) const;

    void invalidate_range(kernel::paging::TLBShootdownContext &ctx, void *virt_addr, size_t size_bytes,
                                  bool free);

    kresult_t map(u64 page_addr, void *virt_addr,
                          kernel::paging::Page_Table_Arguments arg);

    ~RISCV64_Page_Table();

    // Clears the TLB cache for the given page
    void invalidate_tlb(void *page);
    void invalidate_tlb(void *start, size_t size);
    void tlb_flush_all();

    inline void arch_specific_shutdown_stuff(unsigned) {}

protected:
    RISCV64_Page_Table() = default;

    /// Frees user space pages. Should be called when deleting the page table
    /// pointer
    void free_user_pages();

private:
    static constexpr u64 ROOT_INIT = -1;
    /// Root node/top level of paging structures
    u64 table_root = ROOT_INIT;

    /// Counter of how many Harts have this page table active
    u64 active_counter = 0;
};

kernel::paging::Page_Info get_kernel_page_mapping(const void *virt_addr);

} // namespace kernel::riscv64::paging
