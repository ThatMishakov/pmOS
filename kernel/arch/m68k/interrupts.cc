#include <types.hh>
#include <interrupts/interrupt_handler.hh>
#include <kern_logger/kern_logger.hh>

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


struct InterruptFrame {
    u32 d[8];
    u32 a[7];
    u16 int_frame[];
};

extern "C" void kernel_exception_handler(InterruptFrame *frame)
{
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

extern "C" void user_exception_handler()
{
    panic("Got a user interrupt");
}
