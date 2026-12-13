#pragma once
#include "arch_paging.hh"
#include "m68k_temp_mapper.hh"

namespace kernel::m68k::paging
{

kresult_t m68040_unmap_page(kernel::paging::ptable_top_ptr_t page_table, kernel::paging::TLBShootdownContext &ctx, void *virt_addr, bool free);
kresult_t m68040_map_page(kernel::paging::ptable_top_ptr_t page_table, phys_addr_t phys_addr, void *virt_addr,
                   kernel::paging::Page_Table_Arguments arg);

void m68040_invalidate_range(kernel::paging::ptable_top_ptr_t page_table, kernel::paging::TLBShootdownContext &ctx, void *virt_addr, size_t size_bytes,
                                  bool free);

void m68040_apply_page_table(kernel::paging::ptable_top_ptr_t page_table);

void *m68040_temp_map(M68K_Temp_Mapper *mapper, kernel::paging::ptable_top_ptr_t phys_frame);
void m68040_return_temp_map(M68K_Temp_Mapper *mapper, void *virt_addr);
void m68040_temp_mapper_init(M68K_Temp_Mapper *mapper, void *virt_addr, u32 kernel_ptable_top);

void m68040_free_root(u32 table_root);
kresult_t m68040_init(u32 &table_root);
void m68040_apply_user(u32 table_root);
kernel::paging::Page_Info m68040_get_page_mapping(kernel::paging::ptable_top_ptr_t table_root, void *virt_addr);
void m68040_free_user_pages(u32 table_root);

} // namespace kernel::m68k::paging
