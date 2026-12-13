/* Copyright (c) 2024, Mikhail Kovalev
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice, this
 *    list of conditions and the following disclaimer.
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
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
 * CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "paging.hh"

#include "assert.h"
#include "mem_object.hh"
#include "temp_mapper.hh"

#include <errno.h>
#include <kern_logger/kern_logger.hh>
#include <lib/memory.hh>
#include <pmos/utility/scope_guard.hh>
#include <processes/tasks.hh>
#include <sched/sched.hh>
#include <types.hh>
#include <utils.hh>
#include <ranges>
#include <algorithm>

using namespace kernel;
using namespace kernel::paging;

Page_Table::~Page_Table()
{
    remove_global_page_tables();

    for (auto &i: paging_regions)
        i.prepare_deletion();

    auto it = paging_regions.begin();
    while (it != paging_regions.end()) {
        auto next = it;
        ++next;

        paging_regions.erase(it);
        it->rcu_free();

        it = next;
    }
}

ReturnStr<Mem_Object_Reference *>
    Page_Table::atomic_create_normal_region(void *page_aligned_start, size_t page_aligned_size,
                                            unsigned access, bool fixed, bool dma,
                                            klib::string name, u64 pattern, bool cow)
{
    unsigned flags = Mem_Object::FLAG_ANONYMOUS;
    if (dma)
        flags |= Mem_Object::FLAG_DMA;
    auto object = Mem_Object::create(page_aligned_size / PAGE_SIZE, flags);
    if (!object)
        return Error(-ENOMEM);

    return atomic_create_mem_object_region(page_aligned_start, page_aligned_size, access & 0x7,
                                           fixed, "anonymous memory", object, cow, 0,
                                           page_aligned_size);
}

ReturnStr<bool> Page_Table::atomic_copy_to_user(void *to, const void *from, size_t size)
{
    Auto_Lock_Scope l(lock);

    Temp_Mapper_Obj<char> mapper(request_temp_mapper());
    u64 page_mask = PAGE_SIZE - 1;
    size_t offset = 0;
    while (offset < size) {
        uintptr_t cur       = reinterpret_cast<uintptr_t>(to) + offset;
        uintptr_t page_base = cur & ~static_cast<uintptr_t>(PAGE_SIZE - 1);
        size_t page_off     = cur - page_base;
        size_t chunk        = PAGE_SIZE - page_off;
        if (chunk > size - offset)
            chunk = size - offset;

        const auto b = prepare_user_page(reinterpret_cast<void *>(page_base), Writeable);
        if (!b.success())
            return b.propagate();
        if (!b.val)
            return false;

        char *ptr = mapper.map(b.val.page_addr);
        memcpy(ptr + page_off, static_cast<const char *>(from) + offset, chunk);
        offset += chunk;
    }

    return true;
}

static bool ranges_intersect(uintptr_t start1, size_t size1, uintptr_t start2, size_t size2)
{
    if (size1 == 0 || size2 == 0)
        return false;

    if (start1 < start2) {
        return start2 - start1 < size1;
    } else {
        return start1 - start2 < size2;
    }
}

kresult_t Page_Table::release_in_range(TLBShootdownContext &ctx, void *start_addr, size_t size)
{
    invalidate_range(ctx, start_addr, size, false);

    const auto unmap_start = reinterpret_cast<uintptr_t>(start_addr);

    // Special case: One large region needs to be split in two, from the middle
    auto it = paging_regions.get_smaller_or_equal(start_addr);
    const uintptr_t region_start = it != paging_regions.end() ? reinterpret_cast<uintptr_t>(it->start_addr) : 0;
    const auto offset = unmap_start - region_start;

    if (it != paging_regions.end() and region_start < unmap_start &&
            offset < it->size && size < it->size - offset) {
        // This is the case when the region needs to be split
        // it is the only case that may fail because the system may not have enough memory to
        // allocate a second region

        auto p = it->punch_hole(start_addr, size);
        if (p)
            return p;
    } else {
        auto it = paging_regions.get_smaller_or_equal(start_addr);
        if (it == paging_regions.end())
            it = paging_regions.begin();

        while (it != paging_regions.end()) {
            const auto region_start =
                reinterpret_cast<uintptr_t>(it->start_addr);

            if (region_start >= unmap_start &&
                region_start - unmap_start >= size)
                break;
            
            auto i = it++;

            // 1 region can be before the one to be released
            if (!ranges_intersect(
                    reinterpret_cast<uintptr_t>(i->start_addr), i->size,
                    reinterpret_cast<uintptr_t>(start_addr), size))
                continue;

            if (region_start < unmap_start) {
                i->trim(i->start_addr, unmap_start - region_start);
            } else {
                const auto offset = region_start - unmap_start;
                const auto removed = size - offset;

                if (removed < i->size) {
                    i->trim(reinterpret_cast<void *>(region_start + removed), i->size - removed);
                } else {
                    i->prepare_deletion();
                    paging_regions.erase(i);
                    i->rcu_free();
                }
            }
        }
    }

    return 0;
}

kresult_t Page_Table::atomic_release_in_range(void *start, size_t size)
{
    Auto_Lock_Scope l(lock);
    auto ctx = TLBShootdownContext::create_userspace(*this);
    return release_in_range(ctx, start, size);
}

ReturnStr<std::pair<void *, size_t>> Page_Table::atomic_transfer_region(const klib::shared_ptr<Page_Table> &to,
                                                     void *region_orig, void *prefered_to,
                                                     unsigned access, bool fixed)
{
    Auto_Lock_Scope_Double scope_lock(lock, to->lock);

    auto reg = paging_regions.find(region_orig);
    if (!reg)
        return Error(-ENOENT);

    auto size = reg->size;

    if ((ulong)prefered_to & 07777)
        prefered_to = nullptr;

    auto start_addr = to->find_region_spot(prefered_to, reg->size, fixed);
    if (!start_addr.success())
        return start_addr.propagate();

    if (fixed) {
        auto ctx = TLBShootdownContext::create_userspace(*to);
        auto r   = to->release_in_range(ctx, start_addr.val, size);
        if (r)
            return Error(r);
    }

    auto ctx    = TLBShootdownContext::create_userspace(*this);
    auto result = reg->move_to(to, start_addr.val, access);
    if (result)
        return Error(result);

    {
        auto ctx = TLBShootdownContext::create_userspace(*this);
        invalidate_range(ctx, region_orig, size, false);
    }

    return std::make_pair(start_addr.val, size);
}

ReturnStr<bool> Page_Table::atomic_page_fault(void *virt_addr, unsigned access_type)
{
    Auto_Lock_Scope l(lock);

    auto &regions = paging_regions;
    auto it       = regions.get_smaller_or_equal(virt_addr);

    if (it != regions.end() and it->is_in_range(virt_addr)) {
        auto r = it->on_page_fault(access_type, virt_addr);
        if (!r.success())
            return r.propagate();

        if (not r.val) {
            auto current_task = sched::get_current_task();

            current_task->cancel_callback = proc::TaskDescriptor::cancel_noop;
            current_task->atomic_block_by_page((void *)virt_addr);
        }

        return r.val;
    } else
        return Error(-EFAULT);
}

ReturnStr<Phys_Mapped_Region *> Page_Table::atomic_create_phys_region(void *page_aligned_start,
                                                                      size_t page_aligned_size,
                                                                      unsigned access, bool fixed,
                                                                      klib::string name,
                                                                      phys_addr_t phys_addr_start,
                                                                      PhysRegionType type)
{
    Auto_Lock_Scope scope_lock(lock);

    auto limit = arch_phys_addr_limit();

    if ((limit and (phys_addr_start >= limit or
        phys_addr_start + page_aligned_size >= limit)) or
        phys_addr_start > phys_addr_start + page_aligned_size)
        return Error(-ENOTSUP);

    auto start_addr = find_region_spot(page_aligned_start, page_aligned_size, fixed);
    if (!start_addr.success())
        return start_addr.propagate();

    klib::unique_ptr<Phys_Mapped_Region> region =
        new Phys_Mapped_Region(start_addr.val, page_aligned_size, klib::forward<klib::string>(name),
                               this, access, phys_addr_start, type);

    if (!region)
        return Error(-ENOMEM);

    if (fixed) {
        auto ctx = TLBShootdownContext::create_userspace(*this);
        release_in_range(ctx, start_addr.val, page_aligned_size);
    }

    paging_regions.insert(region.get());

    return region.release();
}

ReturnStr<Mem_Object_Reference *> Page_Table::atomic_create_mem_object_region(
    void *page_aligned_start, size_t page_aligned_size, unsigned access, bool fixed,
    klib::string name, klib::shared_ptr<Mem_Object> object, bool cow,
    u64 object_offset_bytes, u64 object_size_bytes) noexcept
{
    Auto_Lock_Scope scope_lock(lock);

    if (cow and object->is_dma())
        return Error(-EINVAL);

    auto start_addr = find_region_spot(page_aligned_start, page_aligned_size, fixed);
    if (!start_addr.success())
        return start_addr.propagate();

    auto addr_reasonable = [&]() {
        auto it = paging_regions.get_smaller_or_equal(start_addr.val);
        if (it != paging_regions.end() and it->is_in_range(start_addr.val))
            return false;

        auto it2 = paging_regions.lower_bound(start_addr.val);
        if (it2 != paging_regions.end() and it2->start_addr < (char *)start_addr.val + page_aligned_size)
            return false;

        return true;
    };

    assert(addr_reasonable() or fixed or !"Region overlaps with existing region");

    if (not cow and object_size_bytes != page_aligned_size)
        return Error(-EINVAL);

    if ((object_offset_bytes & (PAGE_SIZE - 1)) != 0)
        return Error(-EINVAL);

    auto region = klib::make_unique<Mem_Object_Reference>(
        start_addr.val, page_aligned_size, klib::forward<klib::string>(name), this, access, object,
        object_offset_bytes, cow, object_size_bytes);

    if (!region)
        return Error(-ENOMEM);

    if (fixed) {
        assert(start_addr.val == page_aligned_start);

        auto ctx = TLBShootdownContext::create_userspace(*this);
        auto r   = release_in_range(ctx, start_addr.val, page_aligned_size);
        if (r)
            return Error(r);
    }

    paging_regions.insert(region.get());
    return Success(region.release());
}

Page_Table::RegionsRBTree::RBTreeIterator Page_Table::get_region(void *page)
{
    auto it = paging_regions.get_smaller_or_equal(page);
    if (it == paging_regions.end() or not it->is_in_range(page))
        return paging_regions.end();

    return it;
}

bool Page_Table::can_takeout_page(void *page_addr) noexcept
{
    auto it = paging_regions.get_smaller_or_equal(page_addr);
    if (it == paging_regions.end() or not it->is_in_range(page_addr))
        return false;

    return it->can_takeout_page();
}

ReturnStr<void *> Page_Table::find_region_spot(void *desired_start, size_t size, bool fixed)
{
    if (size == 0)
        return Error(-EINVAL);

    const auto start = reinterpret_cast<uintptr_t>(desired_start);
    const auto limit = reinterpret_cast<uintptr_t>(user_addr_max());
    if (limit != 0 && size > limit)
        return Error(-ENOMEM);

    const uintptr_t max_start = limit - size;
    bool valid_addr = start <= max_start;

    bool region_ok = valid_addr && (fixed || desired_start != nullptr);

    if (region_ok) {
        auto it = paging_regions.get_smaller_or_equal(desired_start);
        if (it != paging_regions.end() and it->is_in_range(desired_start))
            region_ok = false;
    }

    if (region_ok) {
        auto it = paging_regions.lower_bound(desired_start);
        if (it != paging_regions.end() and reinterpret_cast<uintptr_t>(it->start_addr) - start < size)
            region_ok = false;
    }

    // If the new region doesn't overlap with anything, just use it
    if (region_ok) {
        return desired_start;
    } else {
        if (fixed && valid_addr)
            return desired_start;
        else if (fixed)
            return Error(-ENOMEM);

        uintptr_t addr = PAGE_SIZE;
        auto it    = paging_regions.begin();
        while (it != paging_regions.end()) {
            if (addr > max_start)
                return Error(-ENOMEM);

            const auto next_start = reinterpret_cast<uintptr_t>(it->start_addr);

            if (next_start >= addr && next_start - addr >= size)
                return reinterpret_cast<void *>(addr);

            const auto region_end =
                reinterpret_cast<uintptr_t>(it->addr_end());
            if (region_end == 0)
                return Error(-ENOMEM);
            if (region_end > addr)
                addr = region_end;
            
            ++it;
        }

        if (addr > max_start)
            return Error(-ENOMEM);

        return reinterpret_cast<void *>(addr);
    }
}

ReturnStr<Page_Info> Page_Table::prepare_user_page(void *virt_addr, unsigned access_type)
{
    virt_addr = (void *)((ulong)virt_addr & ~(ulong)(PAGE_SIZE - 1));

    auto it = paging_regions.get_smaller_or_equal(virt_addr);

    if (it == paging_regions.end() or not it->is_in_range(virt_addr))
        return Error(-EFAULT);

    return it->get_page(virt_addr, access_type);
}

void Page_Table::unblock_tasks(void *page)
{
    panic("TODO");
    // for (const auto &it: owner_tasks)
    //     it->atomic_try_unblock_by_page(page);
}

void Page_Table::apply_cpu(sched::CPU_Info *cpu)
{
    assert(cpu == sched::get_cpu_struct());
    assert(cpu->page_table_generation == -1); // Assert it is not in the list

    Auto_Lock_Scope l(active_cpus_lock);
    // Do it here so that waiter can check it without locking
    auto count = __atomic_add_fetch(&active_cpus_count[paging_generation], 1, __ATOMIC_RELAXED);
    assert(count > 0);

    cpu->page_table_generation = paging_generation;
    active_cpus[paging_generation].push_back(cpu);
}

void Page_Table::unapply_cpu(sched::CPU_Info *cpu)
{
    assert(cpu == sched::get_cpu_struct());
    assert(cpu->page_table_generation != -1); // Assert it is in the list

    auto generation = cpu->page_table_generation;
    Auto_Lock_Scope l(active_cpus_lock);
    auto count = __atomic_sub_fetch(&active_cpus_count[generation], 1, __ATOMIC_RELAXED);
    assert(count >= 0);

    cpu->page_table_generation = -1;
    active_cpus[generation].remove(cpu);
}

static TLBShootdownContext *kernel_shootdown_desc = nullptr;
int kernel::paging::kernel_pt_generation          = 0;

// bruh
int kernel_pt_active_cpus_count[2] = {0, 0};

void Page_Table::trigger_shootdown(Page_Table *maybe_page_table, sched::CPU_Info *cpu)
{
    if (!cpu) {
        // Casual early boot kernel shootdown
        assert(!maybe_page_table);

        assert(kernel_shootdown_desc != nullptr);
        auto &desc = *kernel_shootdown_desc;

        arch_tlb_flush_begin(true);

        for (auto page: desc.iterate_over_pages())
            invalidate_tlb_kernel(page);

        for (auto range: desc.iterate_over_ranges())
            invalidate_tlb_kernel(range.start, range.size);

        arch_tlb_finalize(true);
        return;   
    }

    if (kernel_pt_generation != cpu->kernel_pt_generation) {
        assert(kernel_pt_generation != -1);
        // Kernel shootdown

        assert(kernel_shootdown_desc != nullptr);
        auto &desc = *kernel_shootdown_desc;

        arch_tlb_flush_begin(true);

        for (auto page: desc.iterate_over_pages())
            invalidate_tlb_kernel(page);

        for (auto range: desc.iterate_over_ranges())
            invalidate_tlb_kernel(range.start, range.size);

        arch_tlb_finalize(true);

        int old_gen = cpu->kernel_pt_generation;
        int new_gen = kernel_pt_generation;

        cpu->kernel_pt_generation = new_gen;

        __atomic_add_fetch(&kernel_pt_active_cpus_count[new_gen], 1, __ATOMIC_RELAXED);
        __atomic_sub_fetch(&kernel_pt_active_cpus_count[old_gen], 1, __ATOMIC_RELEASE);

    } else {
        assert(cpu == sched::get_cpu_struct());
        assert(cpu->page_table_generation != -1);
        assert(maybe_page_table != nullptr);

        Auto_Lock_Scope l(maybe_page_table->active_cpus_lock);

        if (maybe_page_table->paging_generation == cpu->page_table_generation)
            return;

        auto current_generation = cpu->page_table_generation;
        auto next_generation    = current_generation == 0 ? 1 : 0;

        assert(maybe_page_table->shootdown_descriptor != nullptr);
        auto &desc = *maybe_page_table->shootdown_descriptor;

        arch_tlb_flush_begin(false);

        if (desc.flush_all()) {
            maybe_page_table->tlb_flush_all();
        } else {
            for (auto page: desc.iterate_over_pages())
                maybe_page_table->invalidate_tlb(page);

            for (auto range: desc.iterate_over_ranges())
                maybe_page_table->invalidate_tlb(range.start, range.size);
        }

        if (desc.get_arch_flags())
            maybe_page_table->arch_specific_shutdown_stuff(desc.get_arch_flags());

        arch_tlb_finalize(false);

        // Make sure the invalidation is done before the generation change
        __sync_synchronize();

        // I think the order shouldn't matter
        __atomic_add_fetch(&maybe_page_table->active_cpus_count[next_generation], 1, __ATOMIC_RELAXED);

        maybe_page_table->active_cpus[current_generation].remove(cpu);
        maybe_page_table->active_cpus[next_generation].push_back(cpu);

        cpu->page_table_generation = next_generation;

        // Not sure about the order here though
        // TODO: ???
        __atomic_sub_fetch(&maybe_page_table->active_cpus_count[current_generation], 1, __ATOMIC_RELEASE);
    }
}

kresult_t Page_Table::atomic_delete_region(void *region_start)
{
    Auto_Lock_Scope l(lock);

    auto region = get_region(region_start);
    if (region == paging_regions.end())
        return -ENOENT;

    auto region_size = region->size;

    region->prepare_deletion();
    paging_regions.erase(region);
    region->rcu_free();

    auto ctx = TLBShootdownContext::create_userspace(*this);

    invalidate_range(ctx, region_start, region_size, false);
    unblock_tasks_range(region_start, region_size);

    return 0;
}

kresult_t Page_Table::map(Page_Info info, void *virt_addr)
{
    auto args = info.to_page_table_args();
    return map(info.page_addr, virt_addr, args);
}

void Page_Table::unblock_tasks_range(void *blocked_by_page, size_t size_bytes)
{
    // TODO
}

TLBShootdownContext TLBShootdownContext::create_userspace(Page_Table &page_table)
{
    // TODO: Maybe couple this with lock?
    assert(page_table.lock.is_locked());

    TLBShootdownContext ctx;
    ctx.page_table   = &page_table;
    ctx.pages_count  = 0;
    ctx.ranges_count = 0;

    return ctx;
}

TLBShootdownContext TLBShootdownContext::create_kernel()
{
    TLBShootdownContext ctx;
    ctx.page_table   = nullptr;
    ctx.pages_count  = 0;
    ctx.ranges_count = 0;

    return ctx;
}

void TLBShootdownContext::invalidate_page(void *page)
{
    const phys_addr_t PAGE_MASK = ~(PAGE_SIZE - 1);
    page = (void *)((ulong)page & PAGE_MASK);

    if ((pages_count == MAX_PAGES) and for_kernel())
        finalize();

    if (pages_count >= MAX_PAGES)
        return;

    pages[pages_count] = page;    
    pages_count++;
}

bool TLBShootdownContext::flush_all() const
{
    return (pages_count >= MAX_PAGES) or (ranges_count > MAX_RANGES) or flush_all_flag;
}

bool TLBShootdownContext::empty() const { return pages_count == 0 and ranges_count == 0 and !flush_all_flag; }
bool TLBShootdownContext::for_kernel() const { return page_table == nullptr; }

namespace kernel::sched
{
extern bool cpu_struct_works;
extern bool other_cpus_online;
} // namespace kernel::sched

// TODO: This can be removed later...
static Spinlock shootdown_barrier; 

void kernel::paging::online_cpu(sched::CPU_Info *cpu)
{
    assert(cpu == sched::get_cpu_struct());
    assert(cpu->kernel_pt_generation == -1);

    {
        Auto_Lock_Scope l(shootdown_barrier);
        cpu->kernel_pt_generation = __atomic_load_n(&kernel::paging::kernel_pt_generation, __ATOMIC_ACQUIRE);
        __atomic_add_fetch(&kernel_pt_active_cpus_count[cpu->kernel_pt_generation], 1, __ATOMIC_RELAXED);
    }

    flush_tlb_kernel();
}

void kernel::paging::offline_cpu(sched::CPU_Info *cpu)
{
    assert(cpu == sched::get_cpu_struct());
    assert(cpu->kernel_pt_generation != -1);

    __atomic_sub_fetch(&kernel_pt_active_cpus_count[cpu->kernel_pt_generation], 1, __ATOMIC_RELEASE);
    cpu->kernel_pt_generation = -1;
}

void TLBShootdownContext::finalize()
{
    if (empty() && !arch_flags)
        return;

    assert(for_kernel() || sched::cpu_struct_works ||
           !"CPU struct is not working (kernel uninitialized) and invalidating userspace pages");

    sched::CPU_Info *my_cpu{};
    if (sched::cpu_struct_works && sched::other_cpus_online)
        my_cpu = sched::get_cpu_struct(); 

    bool skip_ipis = !my_cpu || arch_tlb_dont_ipi();

    if (for_kernel()) {
        Auto_Lock_Scope l(shootdown_barrier);

        kernel_shootdown_desc = this;

        int old_generation   = kernel_pt_generation;
        if (my_cpu) {
            kernel_pt_generation = kernel_pt_generation == 0 ? 1 : 0;
            __sync_synchronize();
        }

        if (!skip_ipis)
            for (auto cpu: sched::cpus) {
                if (cpu == my_cpu)
                    continue;
                if (cpu->kernel_pt_generation != old_generation)
                    continue;
                cpu->ipi_tlb_shootdown();
            }

        Page_Table::trigger_shootdown(nullptr, my_cpu);

        if (!skip_ipis)
        while (__atomic_load_n(&kernel_pt_active_cpus_count[old_generation], __ATOMIC_ACQUIRE))
            spin_pause();
    } else {
        int old_generation;

        Auto_Lock_Scope l(shootdown_barrier);
        {
            Auto_Lock_Scope l2(page_table->active_cpus_lock);
            // flip generation and notify other CPUs
            old_generation                   = page_table->paging_generation;
            page_table->paging_generation    = page_table->paging_generation == 0 ? 1 : 0;
            page_table->shootdown_descriptor = this;

            if (!skip_ipis)
                for (auto &cpu: page_table->active_cpus[old_generation]) {
                    if (&cpu == my_cpu)
                        continue;
                    cpu.ipi_tlb_shootdown();
                }
        }

        // If this CPU has this page table, also flush it
        if (my_cpu->current_task->page_table.get() == page_table)
            Page_Table::trigger_shootdown(page_table, my_cpu);

        if (!skip_ipis)
        // Wait for other CPUs
        while (__atomic_load_n(&page_table->active_cpus_count[old_generation], __ATOMIC_ACQUIRE)) {
            spin_pause();
        }
    }

    // Allow finalize() to be called again
    pages_count  = 0;
    ranges_count = 0;
}

void TLBShootdownContext::invalidate_all()
{
    assert(!for_kernel() && "invalidate_all() should not be called for kernel shootdown");
    flush_all_flag = true;
}

pmos::containers::vector<MemoryRegion> kernel::paging::memory_map;

bool Page_Table::is_mapped(void *ptr) const
{
    auto dispatch = [&](const auto &arch) {
        if constexpr (requires { arch.is_mapped(ptr); }) {
            return arch.is_mapped(ptr);
        } else {
            return arch.get_page_mapping(ptr).is_allocated;
        }
    };
    return dispatch(static_cast<const Arch_Page_Table &>(*this));
}

void kernel::paging::unmap_kernel_pages(TLBShootdownContext &ctx, void *virt_addr, size_t size_bytes, bool free)
{
    for (size_t i = 0; i < size_bytes; i += PAGE_SIZE)
        unmap_kernel_page(ctx, (void *)((char *)virt_addr + i), free);
}

bool kernel::paging::region_is_usable_ram(MemoryRegionType type)
{
    return type == MemoryRegionType::Usable
           || type == MemoryRegionType::UsableReservedOnBoot
           || type == MemoryRegionType::ACPIReclaimable;
}

Memory_Type kernel::paging::memory_type_for_phys_addr(phys_addr_t phys_addr)
{
    auto it = std::ranges::upper_bound(memory_map, phys_addr, {}, &MemoryRegion::start);

    if (it == memory_map.begin())
        return Memory_Type::IONoCache;
    --it;
    if (phys_addr >= it->start + it->size)
        return Memory_Type::IONoCache;

    if (it->type == MemoryRegionType::Framebuffer)
        return Memory_Type::Framebuffer;
    else if (region_is_usable_ram(it->type))
        return Memory_Type::Normal;
    else
        return Memory_Type::IONoCache;
}

bool Page_Table::page_pending(void *virt_addr) const
{
    panic("page table page_pending() not implemented");
}

void Page_Table::atomic_push_blocked_task(proc::TaskDescriptor *task, const void *page)
{
    panic("atomic_push_blocked_page() not implemented");
}

void Page_Table::invalidate(TLBShootdownContext &ctx, void *virt_addr, bool free)
{
    auto dispatch = [&](auto &arch) {
        if constexpr (requires { arch.invalidate(ctx, virt_addr, free); }) {
            arch.invalidate(ctx, virt_addr, free);
        } else {
            arch.invalidate_range(ctx, virt_addr, PAGE_SIZE, free);
        }
    };
    dispatch(static_cast<Arch_Page_Table &>(*this));
}

klib::shared_ptr<Page_Table> Page_Table::create_empty(int flags)
{
    klib::shared_ptr<Page_Table> new_table =
        klib::unique_ptr<Page_Table>(new Page_Table());
    if (not new_table)
        return nullptr;

    new_table->flags = flags;

    if (new_table->init() != 0)
        return nullptr;

    auto r = insert_global_page_tables(new_table);
    if (r)
        return nullptr;

    return new_table;
}

klib::shared_ptr<Page_Table> Page_Table::create_clone()
{
    klib::shared_ptr<Page_Table> new_table =
        klib::unique_ptr<Page_Table>(new Page_Table());
    if (not new_table)
        return nullptr;

    new_table->flags = flags;

    if (new_table->init() != 0)
        return nullptr;

    Auto_Lock_Scope_Double scope_guard(this->lock, new_table->lock);
    
    free_user_pages();
    {
        auto ctx = TLBShootdownContext::create_userspace(*this);
        ctx.invalidate_all();
    }

    for (auto &reg: this->paging_regions) {
        auto result = reg.clone_to(new_table, reg.start_addr, reg.access_type);
        if (result)
            return nullptr;
    }

    auto r = insert_global_page_tables(new_table);
    if (r)
        return nullptr;

    return new_table;
}

using page_table_map = pmos::containers::map<u64, klib::weak_ptr<Page_Table>>;
static page_table_map global_page_tables;
static Spinlock page_table_index_lock;

kresult_t Page_Table::insert_global_page_tables(klib::shared_ptr<Page_Table> table)
{
    Auto_Lock_Scope local_lock(page_table_index_lock);
    auto ret = global_page_tables.insert_noexcept({table->id, table});
    if (ret.first == global_page_tables.end())
        return -ENOMEM;

    return 0;
}

void Page_Table::remove_global_page_tables()
{
    Auto_Lock_Scope local_lock(page_table_index_lock);
    global_page_tables.erase(id);
}

klib::shared_ptr<Page_Table> Page_Table::get_page_table(u64 id)
{
    Auto_Lock_Scope local_lock(page_table_index_lock);
    auto it = global_page_tables.find(id);
    if (it == global_page_tables.end())
        return nullptr;
    return it->second.lock();
}

bool Page_Table::is_32bit() const
{
    if constexpr (std::is_base_of_v<Is32BitOnlyArch, Page_Table>) {
        return true;
    }

    return (flags & FLAG_32BIT) != 0;
}
