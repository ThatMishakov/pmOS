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

#include "exceptions_managers.hh"
#include <inttypes.h>

#include <cpus/sse.hh>
#include <kern_logger/kern_logger.hh>
#include <memory/paging.hh>
#include <processes/syscalls.hh>
#include <processes/tasks.hh>
#include <stdlib.h>
#include <utils.hh>
#include <x86_asm.hh>
#include <interrupts/apic.hh>
#include <cpus/ipi.hh>
#include <signal.h>

using namespace kernel;
using namespace kernel::log;
using namespace kernel::sched;
using namespace kernel::proc;
using namespace kernel::paging;
using namespace kernel::x86;


static void print_registers(const Task_Regs &regs, Logger &logger)
{
    logger.printf(" => %%rdi: 0x%lx\n", regs.rdi);
    logger.printf(" => %%rsi: 0x%lx\n", regs.rsi);
    logger.printf(" => %%rdx: 0x%lx\n", regs.rdx);
    logger.printf(" => %%rcx: 0x%lx\n", regs.rcx);
    logger.printf(" => %%r8:  0x%lx\n", regs.r8);
    logger.printf(" => %%r9:  0x%lx\n", regs.r9);
    logger.printf(" => %%rax: 0x%lx\n", regs.rax);
    logger.printf(" => %%r10: 0x%lx\n", regs.r10);
    logger.printf(" => %%r11: 0x%lx\n", regs.r11);

    logger.printf(" => %%rbx: 0x%lx\n", regs.rbx);
    logger.printf(" => %%rbp: 0x%lx\n", regs.rbp);
    logger.printf(" => %%r12: 0x%lx\n", regs.r12);
    logger.printf(" => %%r13: 0x%lx\n", regs.r13);
    logger.printf(" => %%r14: 0x%lx\n", regs.r14);
    logger.printf(" => %%r15: 0x%lx\n", regs.r15);

    logger.printf(" => %%rip: 0x%lx\n", regs.rip);
    logger.printf(" => %%rsp: 0x%lx\n", regs.rsp);
    logger.printf(" => %%rflags: 0x%lx\n", regs.rflags);

    logger.printf(" => %%gs offset: 0x%lx\n", regs.gs);
    logger.printf(" => %%fs offset: 0x%lx\n", regs.fs);

    logger.printf(" Entry type: %" PRIu64 "\n", regs.entry_type);

    logger.printf(" Error code: 0x%" PRIx64 "\n", regs.int_err);
}

static void print_registers(TaskDescriptor *task, Logger &logger)
{
    if (not task)
        return;

    logger.printf("Registers for task %" PRIu64 " (%s)\n", task->task_id, task->name.c_str());
    print_registers(task->regs, logger);
}

Task_Regs kernel_interrupt_regs;

void print_kernel_int_stack_trace(Logger &logger)
{
    logger.printf("Kernel stack trace:\n");
    logger.printf("Womp womp");
    // u64 *rbp = (u64 *)kernel_interrupt_regs.rbp;
    // while (rbp) {
    //     auto a    = rbp[1];
    //     auto filt = (u64)a - (u64)_kernel_start + kernel_static;
    //     logger.printf(" => 0x%h (0x%h)\n", a, filt);
    //     rbp = (u64 *)rbp[0];
    // }
}

extern "C" void dbg_main(long code, NestedIntContext *kernel_ctx)
{
    serial_logger.printf("Error! Kernel pagefault! 0x%lx\n", code);
    serial_logger.printf("Registers:\n");
    serial_logger.printf(" => %%rdi: 0x%lx\n", kernel_ctx->rdi);
    serial_logger.printf(" => %%rsi: 0x%lx\n", kernel_ctx->rsi);
    serial_logger.printf(" => %%rdx: 0x%lx\n", kernel_ctx->rdx);
    serial_logger.printf(" => %%rcx: 0x%lx\n", kernel_ctx->rcx);
    serial_logger.printf(" => %%r8:  0x%lx\n", kernel_ctx->r8);
    serial_logger.printf(" => %%r9:  0x%lx\n", kernel_ctx->r9);
    serial_logger.printf(" => %%rax: 0x%lx\n", kernel_ctx->rax);
    serial_logger.printf(" => %%r10: 0x%lx\n", kernel_ctx->r10);
    serial_logger.printf(" => %%r11: 0x%lx\n", kernel_ctx->r11);
    serial_logger.printf(" => %%rbx: 0x%lx\n", kernel_ctx->rbx);
    serial_logger.printf(" => %%rbp: 0x%lx\n", kernel_ctx->rbp);
    serial_logger.printf(" => %%r12: 0x%lx\n", kernel_ctx->r12);
    serial_logger.printf(" => %%r13: 0x%lx\n", kernel_ctx->r13);
    serial_logger.printf(" => %%r14: 0x%lx\n", kernel_ctx->r14);
    serial_logger.printf(" => %%r15: 0x%lx\n", kernel_ctx->r15);
    serial_logger.printf(" => %%rip: 0x%lx\n", kernel_ctx->rip);
    serial_logger.printf(" => %%rsp: 0x%lx\n", kernel_ctx->rsp);
    serial_logger.printf(" => %%rflags: 0x%lx\n", kernel_ctx->rflags);
    // print_registers(kernel_interrupt_regs, bochs_logger);
    // print_kernel_int_stack_trace(bochs_logger);

    serial_logger.printf("Stack trace:\n");
    ulong *rbp = (ulong *)kernel_ctx->rbp;
    while (rbp) {
        serial_logger.printf(" => 0x%lx\n", rbp[1]);
        rbp = (ulong *)rbp[0];
    }

    abort();
}

void print_stack_trace(TaskDescriptor *task, Logger &logger)
{
    if (not task)
        return;

    logger.printf("Stack trace:\n");
    ulong rbp = task->regs.xbp();
    while (rbp) {
        ulong regs[2];
        auto result = copy_from_user((char *)&regs, (const char *)rbp, sizeof(regs));
        if (!result)
            return;

        logger.printf(" => 0x%lx\n", regs[1]);
        rbp = regs[0];
    }
}

extern ulong idle_cr3;

bool page_mapped(void *pagefault_cr2, ulong err);
bool page_mapped_safe(void *pagefault_cr2, ulong err);

extern "C" CPU_Info *find_cpu_info();
void hcf();

extern "C" void pagefault_manager(NestedIntContext *kernel_ctx, ulong err)
{
    if (kernel_ctx) {
        auto c = get_cpu_struct();
        auto pagefault_cr2 = (ulong)getCR2();

        if (pagefault_cr2 > 0x8000000000000000) {
            Temp_Mapper_Obj<u64> idle_mapper(request_temp_mapper());
            u64 *idle_pd = idle_mapper.map(idle_cr3 & 0xfffffffffffff000UL);
            Temp_Mapper_Obj<u64> cr3_mapper(request_temp_mapper());
            u64 *cr3_pd = cr3_mapper.map(getCR3() & 0xfffffffffffff000UL);

            auto paging_levels = 4;
            auto idx = (pagefault_cr2 >> (12 + 9 * (paging_levels - 1))) & 0x1ff;
            if ((idle_pd[idx] & 0x01)) {
                if (not(cr3_pd[idx] & 0x01)) {
                    cr3_pd[idx] = idle_pd[idx];
                    return;
                }

                if (page_mapped((void *)pagefault_cr2, err))
                    return;
            }
        } else {
            if (c->jumpto_func) {
                // This pagefault is normal...
                kernel_ctx->rip = (ulong)c->jumpto_func;
                kernel_ctx->rax = c->jumpto_arg;
                kernel_ctx->rcx = pagefault_cr2;
                return;
            }
        }
        // panic("Pagefault in kernel, error %x at %lx", err, pagefault_cr2);

        // c->pagefault_error = c->nested_int_regs.int_err;

        // kernel_jump_to(deal_with_pagefault_in_kernel);
        
        dbg_main(err, kernel_ctx);
        return;
    }

    CPU_Info *c = get_cpu_struct();

    TaskDescriptor *task = c->current_task;

    // Get the memory location which has caused the fault
    auto virtual_addr = (void *)getCR2();

    // t_print_bochs("Debug: Pagefault %h pid %i (%s) rip %h error %h\n",
    // virtual_addr, task->task_id, task->name.c_str(), task->regs.program_counter(), err);

    auto result = [&]() -> kresult_t {
        Auto_Lock_Scope scope_lock(task->page_table->lock);

        auto &regions       = task->page_table->paging_regions;
        const auto it       = regions.get_smaller_or_equal(virtual_addr);
        const auto addr_all = (u64)virtual_addr & ~07777;

        // Reads can't really be checked on x86, so don't set read flag
        ulong access_mask = (err & 0x002)       ? Generic_Mem_Region::Writeable
                            : 0 | (err & 0x010) ? Generic_Mem_Region::Executable
                                                : 0;

        if (it != regions.end() and it->is_in_range(virtual_addr)) {
            auto r = it->on_page_fault(access_mask, virtual_addr);
            if (!r.success())
                return r.result;
            if (!r.val) {
                task->cancel_callback = TaskDescriptor::cancel_noop;
                task->atomic_block_by_page((void *)addr_all);
            }

            return 0;
        }
        return -EFAULT;
    }();

    if (result) {
        serial_logger.printf("Debug: Pagefault %p pid %" PRIu64 " (%s) rip 0x%lx error 0x%lx "
                             "returned error %" PRId64 "\n",
                             virtual_addr, task->task_id, task->name.c_str(),
                             task->regs.program_counter(), err, result);
        global_logger.printf("Warning: Pagefault %p pid %" PRIu64 " (%s) rip 0x%lx error "
                             "0x%lx -> %" PRId64 " killing process...\n",
                             virtual_addr, task->task_id, task->name.c_str(),
                             task->regs.program_counter(), err, result);

        print_registers(task, serial_logger);
        print_stack_trace(task, serial_logger);

        task->atomic_kill(128 + SIGSEGV);
    }

    kernel::sched::handle_scheduling();
}

extern "C" void sse_exception_manager(NestedIntContext *kernel_ctx, ulong)
{
    sse::validate_sse();
    get_cpu_struct()->current_task->sse_data.restore_sse();
}

void print_kernel_regs(NestedIntContext *kernel_ctx)
{
    serial_logger.printf_nolock(" => %%rax: 0x%lx\n", kernel_ctx->rax);
    serial_logger.printf_nolock(" => %%rbx: 0x%lx\n", kernel_ctx->rbx);
    serial_logger.printf_nolock(" => %%rcx: 0x%lx\n", kernel_ctx->rcx);
    serial_logger.printf_nolock(" => %%rdx: 0x%lx\n", kernel_ctx->rdx);
    serial_logger.printf_nolock(" => %%rsi: 0x%lx\n", kernel_ctx->rsi);
    serial_logger.printf_nolock(" => %%rdi: 0x%lx\n", kernel_ctx->rdi);
    serial_logger.printf_nolock(" => %%rbp: 0x%lx\n", kernel_ctx->rbp);
    serial_logger.printf_nolock(" => %%r8: 0x%lx\n", kernel_ctx->r8);
    serial_logger.printf_nolock(" => %%r9: 0x%lx\n", kernel_ctx->r9);
    serial_logger.printf_nolock(" => %%r10: 0x%lx\n", kernel_ctx->r10);
    serial_logger.printf_nolock(" => %%r11: 0x%lx\n", kernel_ctx->r11);
    serial_logger.printf_nolock(" => %%r12: 0x%lx\n", kernel_ctx->r12);
    serial_logger.printf_nolock(" => %%r13: 0x%lx\n", kernel_ctx->r13);
    serial_logger.printf_nolock(" => %%r14: 0x%lx\n", kernel_ctx->r14);
    serial_logger.printf_nolock(" => %%r15: 0x%lx\n", kernel_ctx->r15);
    serial_logger.printf_nolock(" => %%rip: 0x%lx\n", kernel_ctx->rip);
    serial_logger.printf_nolock(" => %%rsp: 0x%lx\n", kernel_ctx->rsp);
    serial_logger.printf_nolock(" => %%rflags: 0x%lx\n", kernel_ctx->rflags);
    serial_logger.printf_nolock(" => %%cs: 0x%lx\n", kernel_ctx->cs);
    serial_logger.printf_nolock(" => %%ss: 0x%lx\n", kernel_ctx->ss);
}

extern "C" void general_protection_fault_manager(NestedIntContext *kernel_ctx, ulong err)
{
    if (kernel_ctx) {
        print_kernel_regs(kernel_ctx);
        panic("General protection fault in kernel, error 0x%lx\n", err);
        return;
    }

    task_ptr task = get_cpu_struct()->current_task;
    serial_logger.printf("!!! General Protection Fault (GP) error (segment) 0x%" PRIx64 " "
                         "PID %" PRIu64 " (%s) RIP 0x%lx CS 0x%x... Killing the process\n",
                         task->regs.int_err, task->task_id, task->name.c_str(),
                         task->regs.program_counter(),
                         1234); // task->regs.cs
    print_registers(get_cpu_struct()->current_task, serial_logger);

    global_logger.printf("!!! General Protection Fault (GP) error (segment) 0x%" PRIx64 " "
                         "PID %" PRIu64 " (%s) RIP 0x%lx CS 0x%x... Killing the process\n",
                         task->regs.int_err, task->task_id, task->name.c_str(),
                         task->regs.program_counter(), 1234);
    print_registers(get_cpu_struct()->current_task, global_logger);
    // print_stack_trace(task, global_logger);
    task->atomic_kill(128 + SIGSEGV);

    handle_scheduling();
}

extern "C" void overflow_manager(NestedIntContext *kernel_ctx, ulong)
{
    if (kernel_ctx) {
        print_kernel_regs(kernel_ctx);
        panic("Overflow exception in kernel\n");
        return;
    }

    task_ptr task = get_cpu_struct()->current_task;
    serial_logger.printf("!!! Overflow error 0x%" PRIx64 " RIP 0x%lx RSP 0x%lx PID %" PRIu64 " (%s)\n",
                         task->regs.int_err, task->regs.program_counter(), task->regs.stack_pointer(),
                         task->task_id, task->name.c_str());
    global_logger.printf("!!! Overflow error 0x%" PRIx64 " RIP 0x%lx RSP 0x%lx PID %" PRIu64 " (%s)\n",
                         task->regs.int_err, task->regs.program_counter(), task->regs.stack_pointer(),
                         task->task_id, task->name.c_str());
    task->atomic_kill(128 + SIGFPE);

    kernel::sched::handle_scheduling();
}

extern "C" void simd_fp_exception_manager(NestedIntContext *kernel_ctx, ulong)
{
    if (kernel_ctx) {
        print_kernel_regs(kernel_ctx);
        panic("SIMD FP exception in kernel\n");
        return;
    }

    task_ptr task = get_cpu_struct()->current_task;
    serial_logger.printf("!!! SIMD FP Exception error 0x%" PRIx64 " RIP 0x%lx RSP 0x%lx PID %" PRIu64
                         " (%s)\n",
                         task->regs.int_err, task->regs.program_counter(),
                         task->regs.stack_pointer(), task->task_id, task->name.c_str());
    global_logger.printf("!!! SIMD FP Exception error 0x%" PRIx64 " RIP 0x%lx RSP 0x%lx PID %" PRIu64
                         " (%s)\n",
                         task->regs.int_err, task->regs.program_counter(),
                         task->regs.stack_pointer(), task->task_id, task->name.c_str());
    task->atomic_kill(128 + SIGFPE);

    kernel::sched::handle_scheduling();
}

extern "C" void invalid_opcode_manager(NestedIntContext *kernel_ctx, ulong)
{  
    if (kernel_ctx) {
        print_kernel_regs(kernel_ctx);
        panic("Invalid opcode exception in kernel\n");
        return;
    }

    task_ptr task = get_cpu_struct()->current_task;
    serial_logger.printf("!!! Invalid op-code (UD) instr 0x%lx task %" PRIu64 " (%s)\n",
                         get_cpu_struct()->current_task->regs.program_counter(), task->task_id,
                         task->name.c_str());
    global_logger.printf("!!! Invalid op-code (UD) instr 0x%lx\n",
                         get_cpu_struct()->current_task->regs.program_counter());
    task->atomic_kill(128 + SIGILL);

    kernel::sched::handle_scheduling();
}

extern "C" void stack_segment_fault_manager(NestedIntContext *kernel_ctx, ulong)
{
    if (kernel_ctx) {
        print_kernel_regs(kernel_ctx);
        panic("Stack-Segment Fault in kernel\n");
        return;
    }

    task_ptr task = get_cpu_struct()->current_task;
    serial_logger.printf("!!! Stack-Segment Fault error 0x%" PRIx64 " RIP 0x%lx RSP 0x%lx PID %" PRIu64
                         " (%s)\n",
                         task->regs.int_err, task->regs.program_counter(), task->regs.stack_pointer(),
                         task->task_id, task->name.c_str());
    global_logger.printf("!!! Stack-Segment Fault error 0x%" PRIx64 " RIP 0x%lx RSP 0x%lx\n",
                         task->regs.int_err, task->regs.program_counter(),
                         task->regs.stack_pointer());
    task->atomic_kill(128 + SIGSEGV);

    kernel::sched::handle_scheduling();
}

extern "C" void double_fault_manager(NestedIntContext *kernel_ctx, ulong err)
{
    if (kernel_ctx) {
        print_kernel_regs(kernel_ctx);
        panic("Double fault in kernel, error 0x%lx\n", err);
        return;
    }

    panic("Double fault!!\n");
}

void breakpoint_manager(NestedIntContext *kernel_ctx, ulong err)
{
    global_logger.printf("Warning: hit a breakpoint but it's not implemented\n");
}

void unhandled_exception_manager(NestedIntContext *kernel_ctx, ulong err)
{
    panic("Unhandled exception! Int code %" PRIu64 " error 0x%lx\n", kernel_ctx->fred_int_code, err);
}

void nmi_handler(NestedIntContext *kernel_ctx, ulong err)
{
    panic("NMI received! Error code 0x%lx\n", err);
}

extern "C" void division_error_manager(NestedIntContext *kernel_ctx, ulong)
{
    if (kernel_ctx) {
        print_kernel_regs(kernel_ctx);
        panic("Division error in kernel\n");
        return;
    }

    task_ptr task = get_cpu_struct()->current_task;
    serial_logger.printf("!!! Division error 0x%" PRIx64 " RIP 0x%lx RSP 0x%lx PID %" PRIu64 " (%s)\n",
                         task->regs.int_err, task->regs.program_counter(), task->regs.stack_pointer(),
                         task->task_id, task->name.c_str());
    global_logger.printf("!!! Division error 0x%" PRIx64 " RIP 0x%lx RSP 0x%lx PID %" PRIu64 " (%s)\n",
                         task->regs.int_err, task->regs.program_counter(), task->regs.stack_pointer(),
                         task->task_id, task->name.c_str());
    print_registers(task, serial_logger);
    print_stack_trace(task, serial_logger);
    task->atomic_kill(128 + SIGFPE);

    kernel::sched::handle_scheduling();
}

extern "C" std::array<void (*)(NestedIntContext *, ulong), 32> fred_functions = {
    division_error_manager,      // 0
    unhandled_exception_manager, // 1
    unhandled_exception_manager, // 2
    breakpoint_manager,          // 3
    overflow_manager,            // 4
    unhandled_exception_manager, // 5
    invalid_opcode_manager,      // 6
    sse_exception_manager,       // 7
    double_fault_manager,        // 8
    unhandled_exception_manager, // 9
    unhandled_exception_manager, // 10
    unhandled_exception_manager, // 11
    stack_segment_fault_manager, // 12
    general_protection_fault_manager, // 13
    pagefault_manager,           // 14
    unhandled_exception_manager, // 15
    unhandled_exception_manager, // 16
    unhandled_exception_manager, // 17
    unhandled_exception_manager, // 18
    simd_fp_exception_manager,   // 19
    unhandled_exception_manager, // 20
    unhandled_exception_manager, // 21
    unhandled_exception_manager, // 22
    unhandled_exception_manager, // 23
    unhandled_exception_manager, // 24
    unhandled_exception_manager, // 25
    unhandled_exception_manager, // 26
    unhandled_exception_manager, // 27
    unhandled_exception_manager, // 28
    unhandled_exception_manager, // 29
    unhandled_exception_manager, // 30
    unhandled_exception_manager, // 31
};

extern "C" void programmable_interrupt(u32 intno);
extern "C" void timer_interrupt();

void fred_handle_interrupts(NestedIntContext *kernel_ctx, unsigned vector)
{
    switch (vector) {
    case 0 ... 31:
        panic("Unhandled interrupt %i\n", vector);
        break;
    case 32 ... 47:
        // Dummy ISR (spurious PICs interrupt)
        break;
    case 48 ... 247:
        programmable_interrupt(vector);
        break;
    case 248:
        panic("External interrupt with syscall number!\n");
        break;
    case 249:
        apic_dummy_int_routine();
        break;
    case 250:
        reschedule_isr();
        break;
    case 251:
        ipi_invalidate_tlb_routine();
        break;
    case 252:
        timer_interrupt();
        break;
    case 253:
        lvt0_int_routine();
        break;
    case 254:
        lvt1_int_routine();
        break;
    case 255:
        apic_spurious_int_routine();
        break;
    default:
        assert(false && "Impossible external interrupt");
        break;
    }
}

void fred_int1_handler(NestedIntContext *kernel_ctx, ulong err)
{
    panic("FRED int1 handler called but it's not implemented\n");
}

extern "C" void x86_syscall_handler();

extern "C" void fred_handle(NestedIntContext *kernel_ctx, FREDContext *ctx)
{
    assert(ctx);
    unsigned type = (ctx->ss >> 48) & 0xf;
    unsigned vector = (ctx->ss >> 32) & 0xff;
    auto error_code = ctx->error_code;

    switch(type) {
    case 0: // External interrupt
        fred_handle_interrupts(kernel_ctx, vector);
        break;
    case 2: // NMI
        nmi_handler(kernel_ctx, error_code);
        break;
    case 3: // Exception
        assert(vector < fred_functions.size());
        fred_functions[vector](kernel_ctx, error_code);
        break;
    case 4: // Software int
        x86_syscall_handler();
        break;
    case 5: // INT 1
        fred_int1_handler(kernel_ctx, error_code);
        break;
    case 6: // Software exception (INT3 or INTO)
        breakpoint_manager(kernel_ctx, error_code);
        break;
    case 7: // Syscall/sysenter
        x86_syscall_handler();
        break;
    default:
        assert(false);
        break;
    }
}

extern "C" void fred_nested_syscall()
{
    panic("Fred nested syscall called but this is not used anymore");
}
