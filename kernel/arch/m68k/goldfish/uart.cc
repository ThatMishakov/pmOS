#include <types.hh>
#include <memory/vmm.hh>
#include <memory/paging.hh>

using namespace kernel;

u32 *uart_virt = nullptr;

void printc(int c)
{
    if (uart_virt)
        *uart_virt = c;
}

constexpr u32 UART_PHYS = 0xff008000;

void init_uart()
{
    void *mapping = vmm::kernel_space_allocator.virtmem_alloc(1);
    if (!mapping)
        panic("Failed to alloc virt space for goldfish UART!\n");

    static const paging::Page_Table_Arguments arg = {
        .readable = true,
        .writeable = true,
        .user_access = false,
        .global = false,
        .execution_disabled = true,
        .extra = PAGE_SPECIAL,
        .cache_policy = paging::Memory_Type::IONoCache,
    };
    paging::map_kernel_page(UART_PHYS, mapping, arg);
    uart_virt = (u32 *)mapping;
}
