#include <types.hh>
#include <interrupts/interrupt_handler.hh>
#include <kern_logger/kern_logger.hh>
#include <sched/sched.hh>
#include <processes/tasks.hh>
#include <memory/paging.hh>
#include <cinttypes>
#include <signal.h>
#include <processes/syscalls.hh>

using namespace kernel;

namespace kernel::interrupts
{

void interrupt_enable(InterruptHandler *handler)
{
    panic("not implemented");
}
void interrupt_disable(InterruptHandler *handler)
{
    panic("not implemented");
}
void interrupt_complete(InterruptHandler *handler)
{
    panic("not implemented");
}

ReturnStr<InterruptHandler *> allocate_or_get_handler(u32 gsi, bool edge_triggered, bool active_low)
{
    panic("not implemented");
}

} // namespace kernel::interrupts

constexpr u32 ACCESS_FAULT = 2;
constexpr u32 ADDRESS_FAULT = 3;
constexpr u32 TRAP0 = 32;
constexpr u32 TRAP15 = 47;

struct InterruptFrame {
    u32 d[8];
    u32 a[7];
    u16 int_frame[];
};

u16 interrupt_vector(const u16 *frame)
{
    return (frame[3] & 0x0fff) >> 2;
}

u8 frame_format(const u16 *frame)
{
    return (frame[3] >> 12) & 0x0f;
}

struct FaultAddress {
    void *address;
    unsigned access;
    u8 tm;
};

FaultAddress exception_address(const u16 *frame)
{
    auto format = frame_format(frame);

    switch (format) {
    case 7: {
        return {
            .address = reinterpret_cast<void *>((frame[10] << 16) | frame[11]),
            .access  = (frame[6] & 0x100)
                ? kernel::paging::Generic_Mem_Region::Readable
                : kernel::paging::Generic_Mem_Region::Writeable,
            .tm      = frame[6] & 0x07,
        };
    }
        break;
    default:
        panic("Frame format %u not implemented for exception_address", format);
        return {nullptr, false};
    }
}

FaultAddress exception_address(const proc::TaskDescriptor *task)
{
    assert(task);
    return exception_address(task->regs.interrupt_frame);
}

static void return_to(u16 *stack_frame, void *pc)
{
    // Overwrite the PC and set format to 0
    stack_frame[1] = (u32)pc >> 16;
    stack_frame[2] = (u32)pc & 0xffff;

    stack_frame[3] &= 0x0fff; // Clear format
}

static bool /* handled */ handle_kernel_page_fault(InterruptFrame *frame)
{
    auto [addr, _, tm] = exception_address(frame->int_frame);


    if (tm != 1) {
        log::serial_logger.printf("Kernel page fault at %p, tm %u\n", addr, tm);
        return false;
    }

    auto c = sched::get_cpu_struct();
    if (!c->jumpto_func)
        return false;

    frame->a[0] = c->jumpto_arg;
    frame->a[1] = (u32)addr;
    return_to(frame->int_frame, c->jumpto_func);
    return true;
}

extern "C" void kernel_exception_handler(InterruptFrame *frame)
{
    auto vector = interrupt_vector(frame->int_frame);
    switch (vector) {
    case ACCESS_FAULT:
        if (handle_kernel_page_fault(frame)) {
            return;
        }
        break;
    default:
        break;
    }

    log::serial_logger.printf("Kernel exception: int_frame[0] = 0x%04x\n", frame->int_frame[0]);
    log::serial_logger.printf("Kernel exception: int_frame[1] = 0x%04x\n", frame->int_frame[1]);
    log::serial_logger.printf("Kernel exception: int_frame[2] = 0x%04x\n", frame->int_frame[2]);
    log::serial_logger.printf("Kernel exception: int_frame[3] = 0x%04x\n", frame->int_frame[3]);

    log::serial_logger.printf("d0 = 0x%08x, d1 = 0x%08x, d2 = 0x%08x, d3 = 0x%08x\n", frame->d[0], frame->d[1], frame->d[2], frame->d[3]);
    log::serial_logger.printf("d4 = 0x%08x, d5 = 0x%08x, d6 = 0x%08x, d7 = 0x%08x\n", frame->d[4], frame->d[5], frame->d[6], frame->d[7]);
    log::serial_logger.printf("a0 = 0x%08x, a1 = 0x%08x, a2 = 0x%08x, a3 = 0x%08x\n", frame->a[0], frame->a[1], frame->a[2], frame->a[3]);
    log::serial_logger.printf("a4 = 0x%08x, a5 = 0x%08x, a6 = 0x%08x\n", frame->a[4], frame->a[5], frame->a[6]);

    panic("Got a kernel interrupt");
}

void print_user_regs(const M68kRegs &regs)
{
    log::serial_logger.printf("User registers:\n");
    for (int i = 0; i < 8; ++i) {
        log::serial_logger.printf("d%d = 0x%08x\n", i, regs.d[i]);
    }
    for (int i = 0; i < 7; ++i) {
        log::serial_logger.printf("a%d = 0x%08x\n", i, regs.a[i]);
    }
    log::serial_logger.printf("pc = 0x%08x\n", regs.pc);
    log::serial_logger.printf("sr = 0x%04x\n", regs.sr);
    log::serial_logger.printf("tcb = 0x%08x\n", regs.tcb);
}

void handle_user_page_fault(proc::TaskDescriptor *task)
{
    auto [addr, access_type, _] = exception_address(task);

    auto page_table = task->page_table;
    auto result = page_table->atomic_page_fault(addr, access_type);
    if (!result) {
        static Spinlock print_lock;
        Auto_Lock_Scope lock(print_lock);

        log::serial_logger.printf("Warning: Pagefault 0x%p pid %" PRIu64 " (%s) pc 0x%" PRIx32
                                  " -> %" PRId64 " killing process...\n",
                                  addr, task->task_id, task->name.c_str(), task->regs.pc, result.result);
        log::global_logger.printf("Warning: Pagefault 0x%p pid %" PRIu64 " (%s) pc 0x%" PRIx32
                                  " -> %" PRId64 " killing process...\n",
                                  addr, task->task_id, task->name.c_str(), task->regs.pc, result.result);
        print_user_regs(task->regs);
        task->atomic_kill(SIGSEGV + 128);
    }
}

extern "C" void user_exception_handler()
{
    auto c = sched::get_cpu_struct();
    auto task = c->current_task;

    auto vector = interrupt_vector(task->regs.interrupt_frame);

    switch (vector) {
    case ACCESS_FAULT:
        handle_user_page_fault(task);
        break;
    case TRAP0 ... TRAP15:
        proc::syscalls::syscall_handler();
        break;
    default:
        print_user_regs(task->regs);
        panic("Unhandled user interrupt %u", vector);
        break;
    }

    sched::handle_scheduling();
}
