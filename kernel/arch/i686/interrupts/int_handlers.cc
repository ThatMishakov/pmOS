#include <interrupts/gdt.hh>
#include <inttypes.h>

#include <kern_logger/kern_logger.hh>
#include <paging/x86_paging.hh>
#include <processes/tasks.hh>
#include <sched/sched.hh>
#include <types.hh>
#include <x86_asm.hh>

using namespace kernel::log;
using namespace kernel::x86::interrupts;
using namespace kernel::paging;
using namespace kernel::ia32::paging;
using namespace kernel::x86::sse;
using namespace kernel::x86::paging;
using namespace kernel::sched;

extern "C" void double_fault_handler()
{
    serial_logger.printf("Double fault!!!\n");
    auto tss_selector = str();
    TSS32 *tss          = (TSS32 *)getTSS(tss_selector);
    assert(tss);
    TSS32 *faulting_tss = (TSS32 *)getTSS(tss->link);
    assert(faulting_tss);

    serial_logger.printf("Faulting TSS: %u\n", tss->link);
    serial_logger.printf("Registers:\n");
    serial_logger.printf("EAX: 0x%x (%u)\n", faulting_tss->eax, faulting_tss->eax);
    serial_logger.printf("EBX: 0x%x (%u)\n", faulting_tss->ebx, faulting_tss->ebx);
    serial_logger.printf("ECX: 0x%x (%u)\n", faulting_tss->ecx, faulting_tss->ecx);
    serial_logger.printf("EDX: 0x%x (%u)\n", faulting_tss->edx, faulting_tss->edx);
    serial_logger.printf("ESI: 0x%x (%u)\n", faulting_tss->esi, faulting_tss->esi);
    serial_logger.printf("EDI: 0x%x (%u)\n", faulting_tss->edi, faulting_tss->edi);
    serial_logger.printf("ESP: 0x%x (%u)\n", faulting_tss->esp, faulting_tss->esp);
    serial_logger.printf("EIP: 0x%x (%u)\n", faulting_tss->eip, faulting_tss->eip);
    serial_logger.printf("CS:  0x%x (%u)\n", faulting_tss->cs, faulting_tss->cs);
    serial_logger.printf("SS:  0x%x (%u)\n", faulting_tss->ss, faulting_tss->ss);
    serial_logger.printf("ES:  0x%x (%u)\n", faulting_tss->es, faulting_tss->es);
    serial_logger.printf("DS:  0x%x (%u)\n", faulting_tss->ds, faulting_tss->ds);
    serial_logger.printf("FS:  0x%x (%u)\n", faulting_tss->fs, faulting_tss->fs);
    serial_logger.printf("GS:  0x%x (%u)\n", faulting_tss->gs, faulting_tss->gs);
    serial_logger.printf("ldt: 0x%x (%u)\n", faulting_tss->ldt, faulting_tss->ldt);
    serial_logger.printf("cr3: 0x%x (%u)\n", faulting_tss->cr3, faulting_tss->cr3);

    panic("panicking idk...");
}

struct kernel_registers_context {
    // Order of the (improvised) pushal
    u32 edi;
    u32 esi;
    u32 ebp;
    u32 esp;
    u32 ebx;
    u32 edx;
    u32 ecx;
    u32 eax;

    u32 eip;
    u32 cs;
    u32 eflags;
};

static void print_kernel_registers(kernel_registers_context *c, u32 error_code)
{
    serial_logger.printf("Kernel registers:\n");
    serial_logger.printf("  %%eax: 0x%" PRIx32 "\n"
                         "  %%ebx: 0x%" PRIx32 "\n"
                         "  %%ecx: 0x%" PRIx32 "\n"
                         "  %%edx: 0x%" PRIx32 "\n"
                         "  %%esp: 0x%" PRIx32 "\n"
                         "  %%ebp: 0x%" PRIx32 "\n"
                         "  %%esi: 0x%" PRIx32 "\n"
                         "  %%edi: 0x%" PRIx32 "\n"
                         "  error_code: 0x%" PRIx32 "\n"
                         "  eip: 0x%" PRIx32 "\n"
                         "  cs: 0x%" PRIx32 "\n"
                         "  eflags: 0x%" PRIx32 "\n",
                         c->eax, c->ebx, c->ecx + 16, c->edx, c->esp, c->ebp, c->esi, c->edi,
                         error_code, c->eip, c->cs, c->eflags);
}

void print_registers(const kernel::proc::TaskDescriptor *task, Logger &logger)
{
    assert(task);
    const auto &regs = task->regs;

    logger.printf("Registers for task %" PRIu64 " (%s)\n", task->task_id, task->name.c_str());
    logger.printf(" => %%eax: 0x%lx\n", regs.eax);
    logger.printf(" => %%ebx: 0x%lx\n", regs.ebx);
    logger.printf(" => %%ecx: 0x%lx\n", regs.ecx);
    logger.printf(" => %%edx: 0x%lx\n", regs.edx);
    logger.printf(" => %%esp: 0x%lx\n", regs.esp);
    logger.printf(" => %%ebp: 0x%lx\n", regs.ebp);
    logger.printf(" => %%esi: 0x%lx\n", regs.esi);
    logger.printf(" => %%edi: 0x%lx\n", regs.edi);
    logger.printf(" => %%eip: 0x%lx\n", regs.eip);
    logger.printf(" => %%eflags: 0x%lx\n", regs.eflags);
    logger.printf(" => %%cs: 0x%lx\n", regs.cs);
    logger.printf(" => %%fs: 0x%lx\n", regs.fs);
    logger.printf(" => %%gs: 0x%lx\n", regs.gs);    
}

namespace kernel::ia32::paging
{
extern bool page_mapped(void *pagefault_cr2, ulong err);
}

struct stack_frame;
void print_stack_trace(Logger &logger, stack_frame *s);

extern "C" void page_fault_handler(kernel_registers_context *ctx, u32 err)
{
    auto virtual_addr = (void *)getCR2();

    if (ctx) {
        // attempt to resolve it
        if (!use_pae) {
            Temp_Mapper_Obj<u32> idle_mapper(request_temp_mapper());
            u32 *idle_pd = idle_mapper.map(idle_cr3 & 0xfffff000);
            Temp_Mapper_Obj<u32> cr3_mapper(request_temp_mapper());
            u32 *cr3_pd = cr3_mapper.map(getCR3() & 0xfffff000);

            auto idx = (ulong)virtual_addr >> 22;
            if ((idle_pd[idx] & PAGE_PRESENT) and not(cr3_pd[idx] & PAGE_PRESENT)) {
                cr3_pd[idx] = idle_pd[idx];
                return;
            }

            if (page_mapped((void *)virtual_addr, err))
                return;
        }

        CPU_Info *c = get_cpu_struct();
        if (c->jumpto_func) {
            // This pagefault is normal...
            ctx->eip = (u32)c->jumpto_func;
            ctx->eax = c->jumpto_arg;
            ctx->ecx = (ulong)virtual_addr;
            return;
        }

        serial_logger.printf("Kernel page fault at %p\n", virtual_addr);
        print_kernel_registers(ctx, err);

        print_stack_trace(serial_logger, (stack_frame *)ctx->ebp);

        panic("Kernel pagefault");
    }

    CPU_Info *c = get_cpu_struct();
    auto *task  = c->current_task;

    auto result = [&]() -> kresult_t {
        if (virtual_addr >= task->page_table->user_addr_max())
            return -EFAULT;

        Auto_Lock_Scope scope_lock(task->page_table->lock);

        auto &regions       = task->page_table->paging_regions;
        const auto it       = regions.get_smaller_or_equal(virtual_addr);
        const auto addr_all = (void *)((ulong)virtual_addr & ~07777);

        ulong access_mask = (err & 0x002)       ? Generic_Mem_Region::Writeable
                            : 0 | (err & 0x010) ? Generic_Mem_Region::Executable
                                                : 0;

        if (it != regions.end() and it->is_in_range(virtual_addr)) {
            void *virtual_addr_filtered = (void *)((unsigned long)virtual_addr & ~0xfff);
            auto r                      = it->on_page_fault(access_mask, virtual_addr_filtered);
            if (!r.success())
                return r.result;
            if (!r.val) {
                task->cancel_callback = kernel::proc::TaskDescriptor::cancel_noop;
                task->atomic_block_by_page(addr_all);
            }

            return 0;
        }
        return -EFAULT;
    }();

    if (result) {
        serial_logger.printf("Debug: Pagefault %p pid %" PRIu64 " (%s) rip 0x%lx error 0x%" PRIx32
                             " returned error %" PRId64 "\n",
                             virtual_addr, task->task_id, task->name.c_str(),
                             task->regs.program_counter(), err, result);
        global_logger.printf("Warning: Pagefault %p pid %" PRIu64 " (%s) rip 0x%lx error "
                             "0x%" PRIx32 " -> %" PRId64 " killing process...\n",
                             virtual_addr, task->task_id, task->name.c_str(),
                             task->regs.program_counter(), err, result);

        print_registers(task, serial_logger);
        //  print_stack_trace(task, global_logger);

        task->atomic_kill(SIGSEGV + 128, true);
    }

    kernel::sched::handle_scheduling();
}

extern "C" void general_protection_fault_handler(kernel_registers_context *ctx, u32 err)
{
    if (ctx) {
        print_kernel_registers(ctx, err);
        panic("Kernel general protection fault error 0x%" PRIx32, err);
    }

    auto task = get_cpu_struct()->current_task;
    serial_logger.printf("!!! General Protection Fault (GP) error (segment) 0x%" PRIx32 " "
                         "PID %" PRIu64 " (%s) RIP 0x%lx CS 0x%lx... Killing the process\n",
                         err, task->task_id, task->name.c_str(), task->regs.program_counter(),
                         task->regs.cs);
    // print_registers(get_cpu_struct()->current_task, serial_logger);
    global_logger.printf("!!! General Protection Fault (GP) error (segment) 0x%" PRIx32 " "
                         "PID %" PRIu64 " (%s) RIP 0x%lx CS 0x%lx... Killing the process\n",
                         err, task->task_id, task->name.c_str(), task->regs.program_counter(),
                         task->regs.cs);
    task->atomic_kill(128 + SIGSEGV);
    kernel::sched::handle_scheduling();
}

extern "C" void sse_exception_manager()
{
    validate_sse();
    get_cpu_struct()->current_task->sse_data.restore_sse();
}
