#include "stack.hh"
#include <inttypes.h>
#include <memory/vmm.hh>
#include <memory/pmm.hh>
#include <memory/paging.hh>

using namespace kernel;
using namespace kernel::vmm;
using namespace kernel::pmm;
using namespace kernel::paging;

Kernel_Stack_Pointer::Kernel_Stack_Pointer()
{
    auto vaddr = vmm::kernel_space_allocator.virtmem_alloc(total_size() / PAGE_SIZE);
    if (!vaddr)
        panic("Failed to allocate memory for kernel stack\n");

    auto paddr = pmm::get_memory_for_kernel(stack_size() / PAGE_SIZE);
    if (pmm::alloc_failure(paddr))
        panic("Failed to allocate physical memory for kernel stack\n");

    void *actual_start = (void *)((char *)vaddr + guard_size());

    Page_Table_Arguments arg = {
        .readable = true,
        .writeable = true,
        .user_access = false,
        .global = true,
        .execution_disabled = true,
    };

    auto result = map_kernel_pages(paddr, actual_start, stack_size(), arg);
    if (result)
        panic("Failed to map kernel pages for stack, %" PRId64 "\n", result);

    stack = vaddr;
}

Kernel_Stack_Pointer::~Kernel_Stack_Pointer()
{
    if (stack) {
        auto actual_start = (void *)((char *)stack + guard_size());
        {
            TLBShootdownContext ctx = TLBShootdownContext::create_kernel();
            unmap_kernel_pages(ctx, actual_start, stack_size(), true);
        }
        vmm::kernel_space_allocator.virtmem_free(stack, total_size() / PAGE_SIZE);
    }
}
