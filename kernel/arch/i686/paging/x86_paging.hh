#pragma once
#include <memory/paging_defs.hh>
#include <pmos/containers/map.hh>
#include <types.hh>
#include <lib/memory.hh>

namespace kernel::ia32::paging
{

constexpr u64 PAGE_PRESENT  = 1 << 0;
constexpr u64 PAGE_WRITE    = 1 << 1;
constexpr u64 PAGE_USER     = 1 << 2;
constexpr u64 PAGE_WT       = 1 << 3;
constexpr u64 PAGE_CD       = 1 << 4;
constexpr u64 PAGE_ACCESSED = 1 << 5;
constexpr u64 PAGE_DIRTY    = 1 << 6;
constexpr u64 PAGE_PS       = 1 << 7;
constexpr u64 PAGE_GLOBAL   = 1 << 8;

constexpr u64 PAGE_NX = 1ULL << 63;

constexpr u32 _32BIT_ADDR_MASK = ~0xfff;
constexpr u64 PAE_ADDR_MASK    = 0x7ffffffffffff000ULL;

// typedef uint64_t pae_entry_t [[gnu::aligned(8)]];
typedef uint64_t pae_entry_t;

struct PDPTd {
    pae_entry_t entries[4];
};

struct PDPEPage {
    PDPTd pdpts[127];
    u32 next_phys;
    u32 prev_phys;
    u64 bitmap1;
    u64 bitmap2;
    u32 allocated_count;
    u32 padding;
};

static_assert(sizeof(PDPEPage) == 4096, "PDPEPage size is not 4096");

inline u8 avl_from_page(u32 page) { return (page >> 9) & 0x7; }
inline u32 avl_to_bits(u32 page) { return (page & 0x7) << 9; }

kernel::paging::Memory_Type memory_type_from_page(u32 page);
u32 memory_type_to_bits(kernel::paging::Memory_Type type);

void pae_clear(u32 *pt, unsigned idx);
void pae_store_new(u32 *pt, unsigned idx, u64 value);

class IA32_Page_Table: public kernel::paging::Is32BitOnlyArch
{
public:
    klib::shared_ptr<IA32_Page_Table> create_clone();
    // TODO: Make a pointer...
    void *user_addr_max() const;

    kresult_t init();
    void init_captured(u32 cr3);

    void apply();

    ~IA32_Page_Table();

    void invalidate_tlb(void *page);
    void invalidate_tlb(void *page, size_t size);

    void tlb_flush_all();

    kresult_t map(u64 page_addr, void *virt_addr,
                          kernel::paging::Page_Table_Arguments arg);

    bool is_mapped(void *addr) const;

    void invalidate(kernel::paging::TLBShootdownContext &ctx, void *virt_addr,
                            bool free);
    void invalidate_range(kernel::paging::TLBShootdownContext &ctx, void *virt_addr,
                                  size_t size_bytes, bool free);

    kernel::paging::Page_Info get_page_mapping(void *virt_addr) const;

    kresult_t get_io_permissions();

    void arch_specific_shutdown_stuff(u16 flags);
protected:
    unsigned cr3 = -1;
    phys_addr_t bitmap_pages_phys = (phys_addr_t)-1;

    void free_user_pages();
};

u64 prepare_pt_for(void *virt_addr, kernel::paging::Page_Table_Arguments arg, u32 pt_top_phys);

void free_pae_cr3(u32 cr3);
u32 new_pae_cr3();

bool detect_nx();

extern bool use_pae;
extern bool support_nx;

ReturnStr<u32> create_empty_cr3(bool below_4gb = false);

} // namespace kernel::ia32::paging

namespace kernel::x86::paging {
extern u32 idle_cr3;

}

namespace kernel::paging
{
// Generic functions to map and release pages in kernel, using the active page table
kresult_t map_kernel_page(u64 phys_addr, void *virt_addr, Page_Table_Arguments arg);
kresult_t unmap_kernel_page(kernel::paging::TLBShootdownContext &ctx, void *virt_addr);

kresult_t map_page(kernel::paging::ptable_top_ptr_t page_table, u64 phys_addr, void *virt_addr,
                   Page_Table_Arguments arg);
} // namespace kernel::paging
