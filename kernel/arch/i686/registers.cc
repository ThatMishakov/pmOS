#include "registers.hh"

#include <assert.h>
#include <processes/syscalls.hh>

using namespace kernel::proc;

static void syscall_ret_low(TaskDescriptor *task, i64 value)
{
    task->regs.eax = (u64)value & 0xffffffff;
    task->regs.ebx = (u64)value >> 32;
}

static void syscall_ret_high(TaskDescriptor *task, u64 value)
{
    task->regs.esi = (u64)value & 0xffffffff;
    task->regs.edi = (u64)value >> 32;
}

namespace kernel::proc::syscalls
{

u64 syscall_arg64(TaskDescriptor *task, int arg)
{
    switch (arg) {
    case 0:
        return (u64(task->regs.esi) << 32) | task->regs.ebx;
    case 1:
        return (u64(task->regs.ebp) << 32) | task->regs.edi;
    default:
        assert(!"Too many arguments");
    }
    return 0;
}

ReturnStr<bool> syscall_arg64_checked(TaskDescriptor *task, int arg, u64 &value)
{
    switch (arg) {
    case 0:
        value = (u64(task->regs.esi) << 32) | task->regs.ebx;
        break;
    case 1:
        value = (u64(task->regs.ebp) << 32) | task->regs.edi;
        break;
    default:
        return copy_from_user((char *)&value, (char *)task->regs.esp + (arg - 2) * 8, 8);
    }
    return Success(true);
}

ulong syscall_arg(TaskDescriptor *task, int arg, int args64before)
{
    switch (arg + args64before) {
    case 0:
        return task->regs.ebx;
    case 1:
        return task->regs.esi;
    case 2:
        return task->regs.edi;
    case 3:
        return task->regs.ebp;
    default:
        assert(!"Too many arguments");
    }
    return 0;
}

ReturnStr<bool> syscall_args_checked(TaskDescriptor *task, int arg, int args64before, int count,
                                     ulong *values)
{
    int realargs = arg + args64before;

    for (int i = realargs; i < 4 && i < (realargs + count); i++) {
        values[i - realargs] = syscall_arg(task, i);
    }

    if (realargs + count >= 4) {
        int start = realargs > 4 ? realargs : 4;
        int end   = realargs + count;

        unsigned args[16];
        assert(end - start <= 16);

        auto b = copy_from_user((char *)args, (char *)task->regs.esp + (start - 4) * 4,
                                (end - start) * 4);
        if (!b.success() || !b.val) {
            return b;
        }

        int offset = realargs < 4 ? 4 - realargs : 0;
        for (int i = 0; i < end - start; i++) {
            values[i + offset] = args[i];
        }
    }

    return Success(true);
}

unsigned call_flags(TaskDescriptor *task) { return task->regs.eax; }

void syscall_ret_low(TaskDescriptor *task, i64 value) { ::syscall_ret_low(task, value); }
void syscall_ret_high(TaskDescriptor *task, u64 value) { ::syscall_ret_high(task, value); }
i64 syscall_ret_low(TaskDescriptor *task) { return (i64(task->regs.ebx) << 32) | task->regs.eax; }

} // namespace kernel::syscalls

void TaskDescriptor::arch_set_system(PrivilegeLevel level)
{
    switch (level) {
    case PrivilegeLevel::Kernel:
        regs.cs         = x86::interrupts::KERNEL_THREAD_CODE_SEGMENT;
        regs.entry_type = 4;
        break;
    case PrivilegeLevel::User:
        regs.cs = x86::interrupts::R3_LEGACY_CODE_SEGMENT;
        break;
    }
}

