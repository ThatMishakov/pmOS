#pragma once
#include <memory/temp_mapper.hh>
#include <types.hh>

namespace kernel::m68k::paging
{

struct M68K_Temp_Mapper : public kernel::paging::Temp_Mapper {
    virtual void *kern_map(phys_addr_t phys_frame) override;
    virtual void return_map(void *) override;

    u32 *pt_mapped = nullptr;
    u32 phys_start = 0;
    u32 start_index = 0;
    u32 min_index = 1;

    M68K_Temp_Mapper() = default;
    M68K_Temp_Mapper(void *virt_addr, u32 kernel_ptable_top);
};

extern M68K_Temp_Mapper temp_mapper;

kernel::paging::Temp_Mapper *get_temp_temp_mapper(void *virt_addr, u32 kernel_ptable_top);

} // namespace kernel::m68k::paging