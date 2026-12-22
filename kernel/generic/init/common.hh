#pragma once
#include <types.hh>
#include <pmos/containers/vector.hh>
#include <lib/string.hh>
#include <pmos/load_data.h>
#include <memory/mem_object.hh>
#include <processes/task_group.hh>
#include <memory/pmm.hh>


constexpr phys_addr_t RSDP_INITIALIZER = -1ULL;
extern phys_addr_t rsdp;

extern phys_addr_t temp_alloc_base;
extern phys_addr_t temp_alloc_size;
extern phys_addr_t temp_alloc_reserved;
extern long temp_alloc_entry_id;

extern kernel::pmm::Page::page_addr_t alloc_pages_from_temp_pool(size_t pages);

void init_acpi(phys_addr_t rsdp_addr);

struct boot_module {
    klib::string path;
    klib::string cmdline;

    u64 phys_addr;
    u64 size;

    klib::shared_ptr<kernel::paging::Mem_Object> object;
};

extern pmos::containers::vector<boot_module> modules;

klib::unique_ptr<load_tag_generic> construct_load_tag_for_modules(kernel::proc::TaskGroup *group);
klib::unique_ptr<load_tag_generic> construct_load_tag_platform(kernel::proc::TaskGroup *group);

void early_detect_cpu_features();

void init_scheduling_on_bsp();
void init_smp();

klib::string module_cmdline(char *name, size_t max_len);
klib::string module_path(char *name, size_t max_len);

klib::unique_ptr<load_tag_generic> construct_load_tag_rsdp();

void init_kernel_fb(phys_addr_t fb_phys, unsigned width, unsigned height, unsigned pitch, unsigned bpp, unsigned red_mask, unsigned red_shift, unsigned green_mask, unsigned green_shift, unsigned blue_mask, unsigned blue_shift, unsigned memory_model);

void init_initrd();
