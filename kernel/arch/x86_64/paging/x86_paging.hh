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
#include <types.hh>
#include <memory/paging_defs.hh>
#include <lib/memory.hh>

namespace kernel::x86_64::paging
{

/// @brief Indicates NX (no execute) bit is supported and enabled
extern bool support_nx;
extern bool use_5lvl_paging;


constexpr u64 x86_phys_addr_limit = (1ULL << 52);

/** @brief x86 paging structure, used in PAE, 4 level and 5 level paging
 *
 * This structure is by the x86 CPUs to translate the physical addresses. Each
 * table contains 512 entries and is page aligned. Unless accessing the last
 * level of paging (Page Table itself) or using huge pages, entries point to the
 * next levels of directories untill the end is reached. A very good explanation
 * in https://wiki.osdev.org/Paging
 */
struct x86_PAE_Entry {
    u8 present : 1            = 0;
    u8 writeable : 1          = 0;
    u8 user_access : 1        = 0;
    u8 write_through : 1      = 0;
    u8 cache_disabled : 1     = 0;
    u8 accessed : 1           = 0;
    u8 dirty : 1              = 0;
    u8 pat_size : 1           = 0;
    u8 global : 1             = 0;
    u8 avl : 3                = 0; // Avaliable
    u64 page_ppn : 40         = 0;
    u64 avl2 : 7              = 0;
    u8 pk : 4                 = 0;
    u8 execution_disabled : 1 = 0;

    /// Clears the entry (sets everything to 0, effectively invalidating it),
    /// freeing the page unless the no release flag is set.
    void clear_auto();

    /// Clears the entry without doing any checks
    void clear_nofree();

    u64 page() const;

    u64 to_u64() const;
    static x86_PAE_Entry from_u64(u64 val);
    static x86_PAE_Entry atomic_load(u64 *ptr);
    void atomic_store(u64 *ptr);

    void set_cache_bits(::kernel::paging::Memory_Type type);
    ::kernel::paging::Memory_Type get_cache_type() const;
} PACKED ALIGNED(8);

template<int idx>
requires (idx >= 1 and idx <= 5)
unsigned level_idx(void *ptr)
{
    return (reinterpret_cast<u64>(ptr) >> (9 * idx + 3)) & 0x1ff;
}

class x86_Page_Table
{
public:
    /// True if the page table is used by the current task
    bool is_active() const;

    /// True if the page table is used by other processors
    bool is_used_by_others() const;

    /// Atomically incerement and decrement active counter
    void atomic_active_sum(u64 val) noexcept;

    /**
     * @brief Invalidates the TLB entries for the given page in the given page table
     *
     * @param page Page to be invalidated
     */
    void invalidate_tlb(void *page);
    void invalidate_tlb(void *page, size_t size);

    void tlb_flush_all();

protected:

    u64 active_count = 0;

public:
    u64 pt_top_phys = -1UL;
    u64 bitmap_pages_phys = -1UL;

    u64 get_cr3() const { return (u64)pt_top_phys; }

    /**
     * @brief Maps the page to the virtual address
     *
     * This function maps the specified page to the virtual address with given *arg* arguments and
     * adjusting and allocating memory for the appropriate paging structures as needed (in case of
     * using multi-level page tables)
     *
     * @param page_addr Physical address of the page
     * @param virt_addr Virtual address to where the page shall be mapped
     * @param arg Arguments and protections with which the page should be mapped.
     */
    kresult_t map(u64 page_addr, void *virt_addr,
                          kernel::paging::Page_Table_Arguments arg) noexcept;

    void invalidate(kernel::paging::TLBShootdownContext &ctx, void *virt_addr,
                            bool free);

    /// @brief Checks whether page is mapped
    ///
    /// This function checks whether the page is mapped, without checking the allocation regions.
    /// @returns true if the page is mapped.
    /// @returns false if the page is not mapped.
    bool is_mapped(void *virt_addr) const;

    static inline unsigned pt_index(void *addr)
    {
        u64 index = (u64)addr >> 12;
        return index & 0777;
    }

    static inline unsigned pd_index(void *addr)
    {
        u64 index = (u64)addr >> (12 + 9);
        return index & 0777;
    }

    static inline unsigned pdpt_index(void *addr)
    {
        u64 index = (u64)addr >> (12 + 9 + 9);
        return index & 0777;
    }

    static inline unsigned pml4_index(void *addr)
    {
        u64 index = (u64)addr >> (12 + 9 + 9 + 9);
        return index & 0777;
    }

    static inline unsigned pml5_index(void *addr)
    {
        u64 index = (u64)addr >> (12 + 9 + 9 + 9 + 9);
        return index & 0777;
    }

    /// Gets information for the page mapping.
    kernel::paging::Page_Info get_page_mapping(void *virt_addr) const;

    constexpr static u64 l4_align = 4096UL * 512 * 512 * 512;
    constexpr static u64 l3_align = 4096UL * 512 * 512;
    constexpr static u64 l2_align = 4096UL * 512;
    constexpr static u64 l1_align = 4096UL;

    void apply() noexcept;

    /// Maximum address that a pointer from the userspace can have in a given page table
    void *user_addr_max() const;

    kresult_t get_io_permissions();

    void arch_specific_shutdown_stuff(u16 flags);

    /// @brief Invalidates the pages in the given range, also invalidating TLB entries as needed.
    /// @param virt_addr Virtual address of the start of the region that should be invalidated
    /// @param size_bytes Size of the regions in bytes
    /// @param free Indicates whether the pages should be freed after being invalidated
    void invalidate_range(kernel::paging::TLBShootdownContext &ctx, void *virt_addr,
                                  size_t size_bytes, bool free);

    void init_captured(u64 root);
protected:
    x86_Page_Table() = default;

    // Frees user pages
    void free_user_pages();

    static void free_pt(u64 pt_phys);
    static void free_pd(u64 pd_phys);
    static void free_pdpt(u64 pdpt_phys);
    static void free_pml4(u64 pml4_phys);

    static void map_return_rec_nofree(const x86_PAE_Entry *entry_virt, u64 alignment_log, u64 start,
                                      u64 end, u64 curr_start);

    kresult_t init();
    ~x86_Page_Table();
};

// Maps the pages. Returns the result
u64 map_pages(u64 physical_address, void *virtual_address, size_t size_bytes,
              kernel::paging::Page_Table_Arguments pta, u64 page_table_pointer);

u64 prepare_pt_for(void *virt_addr, kernel::paging::Page_Table_Arguments arg, u64 pt_top_phys);

// Releases cr3
extern "C" void release_cr3(u64 cr3);
bool detect_nx();

}; // namespace kernel::x86_64::paging

extern u64 idle_cr3;

namespace kernel::x86::paging
{
ReturnStr<u64> create_empty_cr3(bool below_4gb = false);
}
