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

#include "interrupts.hh"
#include <inttypes.h>

#include "plic.hh"

#include <assert.h>
#include <cpus/csr.hh>
#include <cpus/floating_point.hh>
#include <kern_logger/kern_logger.hh>
#include <pmos/ipc.h>
#include <processes/tasks.hh>
#include <processes/syscalls.hh>
#include <sched/sched.hh>
#include <sbi/sbi.hh>
#include <utils.hh>

using namespace kernel::riscv64;
using namespace kernel::riscv::interrupts;
using namespace kernel::proc;
using namespace kernel::log;
using namespace kernel::paging;
using namespace kernel::riscv64::paging;
using namespace kernel::sched;

extern "C" void handle_interrupt();

struct fp_s {
    u64 fp;
    u64 ra;
};

u64 get_fp()
{
    u64 fp;
    asm volatile("add %0, x0, fp" : "=r"(fp));
    return fp;
}

extern "C" void allow_access_user();
extern "C" void disallow_access_user();

void print_stack_trace_fp(u64 fp = get_fp())
{
    allow_access_user();
    fp_s *current = (fp_s *)((char *)fp - 16);
    serial_logger.printf("Stack trace:\n");
    for (int i = 0; i < 20; i++) {
        serial_logger.printf("  0x%lx fp 0x%lx\n", current->ra, current->fp);
        if (current->fp == 0 or ((i64)current->fp > 0)) {
            break;
        }
        current = (fp_s *)current->fp - 1;
    }
    disallow_access_user();
}

extern "C" void print_stack_trace() { print_stack_trace_fp(); }

void print_stack_trace(Logger &logger) { print_stack_trace_fp(); }

void print_registers(TaskDescriptor *task, Logger &logger)
{
    logger.printf("Task %" PRIu64 " registers:\n", task->task_id);
    logger.printf("  ra 0x%lx\n", task->regs.ra);
    logger.printf("  sp 0x%lx\n", task->regs.sp);
    logger.printf("  gp 0x%lx\n", task->regs.gp);
    logger.printf("  tp 0x%lx\n", task->regs.tp);
    logger.printf("  t0 0x%lx\n", task->regs.t0);
    logger.printf("  t1 0x%lx\n", task->regs.t1);
    logger.printf("  t2 0x%lx\n", task->regs.t2);
    logger.printf("  s0 0x%lx\n", task->regs.s0);
    logger.printf("  s1 0x%lx\n", task->regs.s1);
    logger.printf("  a0 0x%lx\n", task->regs.a0);
    logger.printf("  a1 0x%lx\n", task->regs.a1);
    logger.printf("  a2 0x%lx\n", task->regs.a2);
    logger.printf("  a3 0x%lx\n", task->regs.a3);
    logger.printf("  a4 0x%lx\n", task->regs.a4);
    logger.printf("  a5 0x%lx\n", task->regs.a5);
    logger.printf("  a6 0x%lx\n", task->regs.a6);
    logger.printf("  a7 0x%lx\n", task->regs.a7);
    logger.printf("  s2 0x%lx\n", task->regs.s2);
    logger.printf("  s3 0x%lx\n", task->regs.s3);
    logger.printf("  s4 0x%lx\n", task->regs.s4);
    logger.printf("  s5 0x%lx\n", task->regs.s5);
    logger.printf("  s6 0x%lx\n", task->regs.s6);
    logger.printf("  s7 0x%lx\n", task->regs.s7);
    logger.printf("  s8 0x%lx\n", task->regs.s8);
    logger.printf("  s9 0x%lx\n", task->regs.s9);
    logger.printf("  s10 0x%lx\n", task->regs.s10);
    logger.printf("  s11 0x%lx\n", task->regs.s11);
    logger.printf("  t3 0x%lx\n", task->regs.t3);
    logger.printf("  t4 0x%lx\n", task->regs.t4);
    logger.printf("  t5 0x%lx\n", task->regs.t5);
    logger.printf("  t6 0x%lx\n", task->regs.t6);
    logger.printf("  pc 0x%lx\n", task->regs.pc);
}

void page_fault(u64 addr, u64 scause)
{
    const u64 page  = (u64)addr & ~0xfffUL;
    void *virt_addr = (void *)addr;

    u64 access_type = 0;
    switch (scause) {
    case INSTRUCTION_PAGE_FAULT:
    case INSTRUCTION_ACCESS_FAULT:
        access_type = Generic_Mem_Region::Executable;
        break;
    case LOAD_PAGE_FAULT:
    case LOAD_ACCESS_FAULT:
        access_type = Generic_Mem_Region::Readable;
        break;
    case STORE_AMO_PAGE_FAULT:
    case STORE_AMO_ACCESS_FAULT:
        access_type = Generic_Mem_Region::Writeable;
        break;
    default:
        panic("Unknown page fault cause 0x%" PRIx64 " at addr 0x%" PRIx64 "\n", scause, addr);
    }

    auto task       = get_cpu_struct()->current_task;
    auto page_table = task->page_table;

    auto result = [&]() -> kresult_t {
        if (scause == INSTRUCTION_ACCESS_FAULT
            or scause == LOAD_ACCESS_FAULT
            or scause == STORE_AMO_ACCESS_FAULT)
            return -EIO;

        Auto_Lock_Scope lock(page_table->lock);

        auto &regions = page_table->paging_regions;
        auto it       = regions.get_smaller_or_equal(virt_addr);

        if (it != regions.end() and it->is_in_range(virt_addr)) {
            auto r = it->on_page_fault(access_type, virt_addr);
            if (!r.success())
                return r.result;

            if (not r.val) {
                task->cancel_callback = TaskDescriptor::cancel_noop;
                task->atomic_block_by_page((void *)page);
            }

            return 0;
        } else
            return -EFAULT;
    }();

    if (result) {
        static Spinlock print_lock;
        Auto_Lock_Scope lock(print_lock);

        serial_logger.printf("Warning: Pagefault %p pid %" PRIu64 " (%s) pc 0x%" PRIx64
                             " error 0x%" PRIx64 " -> %" PRId64 " killing process...\n",
                             virt_addr, task->task_id, task->name.c_str(), task->regs.pc, scause,
                             result);
        global_logger.printf("Warning: Pagefault %p pid %" PRIu64 " (%s) pc 0x%" PRIx64
                             " error 0x%" PRIx64 " -> %" PRId64 " killing process...\n",
                             virt_addr, task->task_id, task->name.c_str(), task->regs.pc, scause,
                             result);

        print_registers(task, serial_logger);
        task->atomic_kill(128 + SIGSEGV);
    }
}

void misaligned_access(u64 addr, u64 )
{
    auto task = get_cpu_struct()->current_task;

    serial_logger.printf("Misaligned access at 0x%" PRIx64 ", task %" PRIu64 " (%s)\n", addr,
                         task->task_id, task->name.c_str());
    print_registers(get_cpu_struct()->current_task, serial_logger);
    task->atomic_kill(128 + SIGSEGV);
}

bool instruction_is_csr(u32 instruction)
{
    // SYSTEM
    return (instruction & 0x7f) == 0x73 and ((instruction >> 12) & 0x3) != 0x0;
}
bool instruction_is_fp_op(u32 instruction)
{
    // MADD, MSUB, NMSUB, NMADD and OP-FP
    return (instruction & 0x63) == 0x43 and (instruction & 0x1c) != 0x18 and
           (instruction & 0x1c) != 0x14;
}
bool instruction_is_fp_ld_st(u32 instruction)
{
    // C extension encoding (16 bit)
    bool compressed = ((instruction & 0x3) == 0b00 or (instruction & 0x3) == 0b10) and
                      ((instruction & 0x6000) == 0x2000);
    // 32 bit encoding
    bool full = (instruction & 0x7f) == 0x07 or (instruction & 0x7f) == 0x27;
    return compressed or full;
}
bool instruction_is_fp_csr(u32 instruction)
{
    u32 csr_imm = instruction >> 20;
    return instruction_is_csr(instruction) and
           (csr_imm == FFLAGS or csr_imm == FRM or csr_imm == FCSR);
}

void illegal_instruction(u32 instruction)
{
    auto task = get_cpu_struct()->current_task;

    auto result = [&]() -> kresult_t {
        if (instruction == 0) {
            auto b =
                copy_from_user((char *)&instruction, (char *)task->regs.pc, sizeof(instruction));

            if (!b.success())
                return b.result;

            if (not b.val) {
                auto page_aligned = task->regs.pc & ~0xfffUL;
                task->cancel_callback = TaskDescriptor::cancel_noop;
                task->atomic_block_by_page((void *)page_aligned);
                return 0;
            }
        }

        if (instruction_is_fp_csr(instruction)) {
            if (not fp::fp_is_supported())
                return -ENOTSUP;

            fp::restore_fp_state(task);
        } else if (instruction_is_fp_op(instruction) or instruction_is_fp_ld_st(instruction)) {
            if (not fp::fp_is_supported())
                return -ENOTSUP;

            if (fp::get_fp_state() != fp::FloatingPointState::Disabled) // FP is enabled but instruction
                                                                // is illegal -> not supported
                return -ENOTSUP;

            fp::restore_fp_state(task);
        } else {
            // What is this
            return -ENOTSUP;
        }

        return 0;
    }();

    if (result) {
        serial_logger.printf("Warning: pid %" PRIu64 " (%s) pc 0x%" PRIx64 " instr 0x%" PRIx32
                             " -> %" PRId64 " killing process...\n",
                             task->task_id, task->name.c_str(), task->regs.pc, instruction, result);
        global_logger.printf("Warning: pid %" PRIu64 " (%s) pc 0x%" PRIx64 " instr 0x%" PRIx32
                             " -> %" PRId64 " killing process...\n",
                             task->task_id, task->name.c_str(), task->regs.pc, instruction, result);

        print_registers(task, serial_logger);
        task->atomic_kill(128 + SIGSEGV);
    }
}

void service_timer_interrupt()
{
    // The SBI timer stays pending until its deadline is moved into the future.
    sbi_set_timer((u64)-1);
    cpu_timer_interrupt();
}

void plic_service_interrupt()
{
    const u32 irq = plic_claim();
    if (irq == 0) {
        // Spurious interrupt
        return;
    }

    // Get handler
    auto handler = get_plic_handler(irq);
    if (handler == nullptr) {
        auto plic = get_plic(irq);
        if (!plic)
            panic("No PLIC found for interrupt %d", irq);

        // Disable the interrupt
        plic_interrupt_disable(*plic, irq - plic->gsi_base);
        plic_complete(*plic, irq - plic->gsi_base);
        return;
    }

    if (handler->send_interrupt_notification() != kernel::interrupts::NotificationResult::Success) {
        auto plic = get_plic(irq);
        if (!plic)
            panic("No PLIC found for interrupt %d", irq);

        plic_interrupt_disable(*plic, irq - plic->gsi_base);
        plic_complete(*plic, irq - plic->gsi_base);
    }
}

extern "C" void clear_soft_interrupt();

void service_software_interrupt()
{
    // The software interrupt is not cleared automatically
    clear_soft_interrupt();

    auto c = get_cpu_struct();

    u32 m = __atomic_fetch_and(&c->ipi_mask, ~c->IPI_MASK, __ATOMIC_SEQ_CST);

    if (m & CPU_Info::IPI_RESCHEDULE)
        reschedule();

    if (m & CPU_Info::IPI_TLB_SHOOTDOWN)
        c->current_task->page_table->trigger_shootdown(c->current_task->page_table.get(), c);

    if (m & CPU_Info:: IPI_CPU_PARK)
        park_self();

    if (m & CPU_Info::IPI_GET_ATTENTION)
        get_attention();
}

extern "C" void nested_interrupt(RiscV64Regs *regs)
{
    u64 scause, stval;
    get_scause_stval(&scause, &stval);
    auto c = get_cpu_struct();
    if ((i64)scause > 0) {
        // Clear last bit
        u64 intno = scause & ~(1UL << 63);

        if (intno == INSTRUCTION_PAGE_FAULT or intno == LOAD_PAGE_FAULT or
            intno == STORE_AMO_PAGE_FAULT or intno == STORE_AMO_ACCESS_FAULT or
            intno == LOAD_ACCESS_FAULT or intno == INSTRUCTION_ACCESS_FAULT) {
                if (stval < 0x8000000000000000UL and c->jumpto_func) {
                    // User page fault

                    regs->pc = (ulong)c->jumpto_func;
                    regs->a0 = c->jumpto_arg;
                    regs->a1 = stval;
                    return;
                }

                if (stval >= ((u64)1 << 63)) {
                    auto idle_pt = get_idle_pt();
                    auto current_pt = get_current_hart_pt();
                    auto idx = top_pt_index(reinterpret_cast<void *>(stval));

                    Temp_Mapper_Obj<u64> idle_mapper(request_temp_mapper());
                    Temp_Mapper_Obj<u64> current_mapper(request_temp_mapper());

                    u64 *idle_pd = idle_mapper.map(idle_pt);
                    u64 *current_pd = current_mapper.map(current_pt);

                    u64 idle_e = __atomic_load_n(idle_pd + idx, __ATOMIC_ACQUIRE);
                    u64 current_e = __atomic_load_n(current_pd + idx, __ATOMIC_ACQUIRE);
                    if ((idle_e & RISCV_PAGE_VALID) && !(current_e & RISCV_PAGE_VALID)) {
                        __atomic_store_n(current_pd + idx, idle_e, __ATOMIC_RELEASE);
                        flush_page(reinterpret_cast<void *>(stval));
                        return;
                    }

                    if (page_mapped(reinterpret_cast<void *>(stval), intno)) {
                        flush_page(reinterpret_cast<void *>(stval));
                        return;
                    }
                }
            }
    }

    panic("nested interrupt! %li", scause);
}

void handle_interrupt()
{
    auto c = get_cpu_struct();
    u64 scause, stval;
    get_scause_stval(&scause, &stval);

    if ((i64)scause < 0) {
        // Clear last bit
        u64 intno = scause & ~(1UL << 63);
        switch (intno) {
        case SOFTWARE_INTERRUPT:
            service_software_interrupt();
            break;
        case TIMER_INTERRUPT:
            service_timer_interrupt();
            break;
        case EXTERNAL_INTERRUPT:
            plic_service_interrupt();
            break;

        default:
            serial_logger.printf("Unknown interrupt: 0x%" PRIx64 "\n", scause);
            panic("Unknown interrupt: 0x%" PRIx64, scause);
        }
    } else {
        switch (scause) {
        case ILLEGAL_INSTRUCTION:
            illegal_instruction(stval);
            break;
        case INSTRUCTION_PAGE_FAULT:
        case LOAD_PAGE_FAULT:
        case STORE_AMO_PAGE_FAULT:
            page_fault(stval, scause);
            break;
        case ENV_CALL_FROM_U_MODE:
            // Advance the program counter to the next instruction
            c->current_task->regs.program_counter() += 4;
            syscalls::syscall_handler();
            break;
        case STORE_AMO_ACCESS_FAULT:
        case LOAD_ACCESS_FAULT:
        case INSTRUCTION_ACCESS_FAULT:
            page_fault(stval, scause);
            break;
        case STORE_AMO_ADDR_MISALIGNED:
        case LOAD_ADDR_MISALIGNED:
        case INSTRUCTION_ADDR_MISALIGNED:
            misaligned_access(stval, scause);
            break;
        default:
            serial_logger.printf("Unknown exception: 0x%" PRIx64 "\n", scause);
            panic("Unknown exception: 0x%" PRIx64, scause);
        }
    }

    handle_scheduling();

    assert(c->nested_level == 1);
}

void arch_specific_park_pre_offline() {}

void hcf();
void arch_specific_park_stop() 
{
    // TODO: Actually stop the CPU with SBI...
    hcf();
}