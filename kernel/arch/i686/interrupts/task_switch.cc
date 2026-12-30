#include <interrupts/gdt.hh>
#include <processes/tasks.hh>
#include <sched/sched.hh>

using namespace kernel;
using namespace kernel::x86::interrupts;

void save_segments(proc::TaskDescriptor *task)
{
    auto cpu = sched::get_cpu_struct();
    task->regs.gs = segment_to_base(cpu->cpu_gdt.user_gs);
    task->regs.fs = segment_to_base(cpu->cpu_gdt.user_fs);
}

void restore_segments(proc::TaskDescriptor *task)
{
    auto cpu = sched::get_cpu_struct();
    cpu->cpu_gdt.user_gs = base_to_user_data_segment(task->regs.gs);
    cpu->cpu_gdt.user_fs = base_to_user_data_segment(task->regs.fs);

    asm ("movw %w0, %%fs" : : "rm"(USER_FS_SEGMENT));
}
