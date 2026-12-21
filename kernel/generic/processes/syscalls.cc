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

#include <inttypes.h>
#include <kernel/attributes.h>
#include <kernel/block.h>
#include <kernel/flags.h>
#include <kernel/messaging.h>
#include <kernel/sysinfo.h>
#include <pmos/containers/vector.hh>
#include <memory/paging.hh>
#include <messaging/messaging.hh>
#include <processes/syscalls.hh>
#include <sched/sched.hh>
#include <utils.hh>
// #include <cpus/cpus.hh>
#include "task_group.hh"
#include <processes/process.hh>
#include <algorithm>

#include <array>
#include <assert.h>
#include <time.h>
#include <clock.hh>
#include <exceptions.hh>
#include <elf.h>
#include <kern_logger/kern_logger.hh>
#include <lib/string.hh>
#include <lib/utility.hh>
#include <memory/mem_object.hh>
#include <pmos/system.h>
#include <sched/sched.hh>
#include <sched/timers.hh>
#include <pmos/memory.h>
#include <pmos/ports.h>
#include <init/common.hh>

#if defined(__x86_64__) || defined(__i386__)
    #include <segments.hh>
#endif

using namespace kernel::log;
using namespace kernel::sched;
using namespace kernel::ipc;
using namespace kernel::paging;
using namespace kernel::interrupts;

ReturnStr<u32> acpi_wakeup_vec();
extern void stop_cpus();
extern void deactivate_page_table();

namespace kernel::proc::syscalls
{

std::array<const char *, 75> syscall_names = {
    "SYSCALL EXIT",
    "SYSCALL GET TASK ID",
    "SYSCALL CREATE PROCESS",
    "SYSCALL CREATE PROCESS",
    "SYSCALL INIT STACK",
    "SYSCALL SET PRIORITY",
    "SYSCALL SET TASK NAME",
    "SYSCALL GET LAPIC ID",
    "SYSCALL CONFIGURE SYSTEM",

    "SYSCALL GET MESSAGE INFO",
    "SYSCALL GET FIRST MESSAGE",
    "SYSCALL SEND MESSAGE RIGHT",
    "SYSCALL PROCESS FOR TASK",
    "SYSCALL CREATE PORT",
    "SYSCALL SET ATTRIBUTE",
    "SYSCALL SET INTERRUPT",
    "SYSCALL CREATE RIGHT",
    "SYSCALL SET NAMESPACE",
    "SYSCALL SET LOG PORT",

    "SYSCALL GET PAGE TABLE",
    "SYSCALL DELETE RECEIVE RIGHT",
    "SYSCALL TRANSFER REGION",
    "SYSCALL CREATE NORMAL REGION",
    "SYSCALL GET REGISTERS",
    "SYSCALL CREATE PHYS REGION",
    "SYSCALL DELETE REGION",
    "SYSCALL UNMAP RANGE",
    "SYSCALL MEM PROTECT",
    "SYSCALL SET REGISTERS",

    "SYSCALL ASSIGN PAGE TABLE",
    "SYSCALL CREATE MEM OBJECT",
    "SYSCALL CREATE TASK GROUP",
    "SYSCALL ADD TO TASK GROUP",
    "SYSCALL REMOVE TASK FROM GROUP",
    "SYSCALL CHECK IF TASK IN GROUP",

    "SYSCALL SET NOTIFY MASK",
    "SYSCALL LOAD EXECUTABLE",
    "SYSCALL CLONE",
    "SYSCALL SET AFFINITY",
    "SYSCALL COMPLETE INTERRUPT",
    "SYSCALL YIELD",
    "SYSCALL MAP MEM OBJECT",
    "SYSCALL UNSET INTERRUPT",
    "SYSCALL GET TIME",
    "SYSCALL GET SYSTEM INFO",
    "SYSCALL KILL TASK",
    "SYSCALL PAUSE TASK",
    "SYSCALL RESUME TASK",
    "SYSCALL GET PAGE ADDRESS",
    "SYSCALL GET INTERRUPT INFO",
    "SYSCALL MEM OBJECT GET PAGE ADDRESS",
    "SYSCALL DELETE PORT",
    "SYSCALL ALLOCATE INTERRUPT",
    "SYSCALL SET RIGHT 0",
    "SYSCALL DELETE SEND RIGHT",
    "SYSCALL ACCEPT RIGHTS",
    "SYSCALL DUP RIGHT",
    "SYSCALL GET MEM OBJECT SIZE",
    "SYSCALL TRANSFER RIGHT",
    "SYSCALL GET RIGHT TYPE",
    "SYSCALL WATCH RIGHT",
    "SYSCALL CREATE TIMER",
    "SYSCALL SET TIMER DEADLINE",
    "SYSCALL DEBUG LOG",
    "SYSCALL FUTEX WAIT",
    "SYSCALL FUTEX WAKE",
    "SYSCALL SLEEP",
    "SYSCALL RESTRICT RIGHT",
    "SYSCALL SET TCB",
    "SYSCALL GET TCB",
    "SYSCALL GET PROCESS ID",
    "SYSCALL RIGHT FOR TASK GROUP",
    "SYSCALL TERMINATE PROCESS",
    "SYSCALL SELECT MESSAGE",
    "SYSCALL GET PLATFORM RESOURCE",
};

const char *syscall_name(unsigned id)
{
    const char *c = "UNKNOWN!";
    if (syscall_names.size() > id)
        c = syscall_names[id];
    return c;
}

using syscall_function = void (*)(TaskDescriptor *task);

std::array<syscall_function, 75> syscall_table = {
    syscall_exit,
    syscall_get_task_id,
    syscall_create_process,
    syscall_start_process,
    syscall_init_stack,
    syscall_set_priority,
    syscall_set_task_name,
    syscall_get_lapic_id,
    syscall_configure_system,

    syscall_get_message_info,
    syscall_get_first_message,
    send_message_right,
    syscall_process_for_task,
    syscall_create_port,
    syscall_set_attribute,
    syscall_set_interrupt,
    syscall_create_right,
    syscall_set_namespace,
    syscall_set_log_port,

    syscall_get_page_table,
    syscall_delete_receive_right,
    syscall_transfer_region,
    syscall_create_normal_region,
    syscall_get_segment,
    syscall_create_phys_map_region,
    syscall_delete_region,
    syscall_unmap_range,
    nullptr,
    syscall_set_segment,

    syscall_assign_page_table,
    syscall_create_mem_object,
    syscall_create_task_group,
    syscall_add_to_task_group,
    syscall_remove_from_task_group,
    syscall_is_in_task_group,

    syscall_set_notify_mask,
    syscall_load_executable,
    syscall_clone,
    syscall_set_affinity,
    syscall_complete_interrupt,
    syscall_yield,
    syscall_map_mem_object,
    nullptr,
    syscall_get_time,
    syscall_system_info,
    syscall_kill_task,
    syscall_pause_task,
    syscall_resume_task,
    syscall_get_page_address,
    syscall_get_interrupt_info,
    syscall_get_page_address_from_object,
    syscall_delete_port,
    syscall_cpu_for_interrupt,
    syscall_set_right0,
    syscall_delete_send_right,
    syscall_accept_rights,
    syscall_dup_right,
    syscall_get_mem_object_size,
    syscall_transfer_right,
    syscall_get_right_type,
    syscall_watch_right,
    syscall_create_timer,
    syscall_set_timer_deadline,
    syscall_debug_log,
    syscall_futex_wait,
    syscall_futex_wake,
    syscall_sleep,
    syscall_restrict_right,
    syscall_set_tcb,
    syscall_get_tcb,
    syscall_get_process_id,
    syscall_right_for_task_group,
    syscall_terminate_process,
    syscall_select_message,
    syscall_get_platform_resource,
};

void syscall_handler()
{
    TaskDescriptor *task = sched::get_cpu_struct()->current_task;

    unsigned call_n = syscall_number(task);

    // The syscall number is sometimes overwritten which causes issues
    // This is a "temporary" workaround
    task->syscall_num = syscall_flags_reg(task);

    // serial_logger.printf("syscall_handler: task: %d (%s) call_n: %x (%s)\n", task->task_id,
    // task->name.c_str(), call_n, syscall_name(call_n));

    // TODO: check permissions

    // t_print_bochs("Debug: syscall %h pid %h (%s) ", call_n,
    // sched::get_cpu_struct()->current_task->task_id,
    // sched::get_cpu_struct()->current_task->name.c_str()); t_print_bochs(" %h %h %h %h %h ", arg1,
    // arg2, arg3, arg4, arg5);
    if (task->attr.debug_syscalls) {
        auto current = sched::get_cpu_struct()->current_task;
        serial_logger.printf("Debug: syscall 0x%x (%u %s) pid %" PRIx64 " (%s)\n", call_n, call_n,
                             syscall_name(call_n), current->task_id, current->name.c_str());
    }

    // TODO: This crashes if the syscall is not implemented
    if (call_n >= syscall_table.size() or syscall_table[call_n] == nullptr) {
        serial_logger.printf("Debug: syscall 0x%x (%u %s) pid %" PRIx64 " (%s) ", call_n, call_n,
                             syscall_name(call_n), task->task_id, task->name.c_str());
        serial_logger.printf(" -> %i (%s)\n", -ENOTSUP, "syscall not implemented");
        syscall_error(task) = -ENOTSUP;
        return;
    }

    syscall_table[call_n](task);

    bool show_errors = false;

    if (show_errors && (syscall_error(task) < 0)) {
        serial_logger.printf("Debug: syscall %u (%s) pid %" PRIu64 " (%s) ", call_n,
                             syscall_name(call_n), task->task_id, task->name.c_str());
        int val = syscall_error(task);
        serial_logger.printf(" -> %i (%s)\n", val, "syscall failed");
    }

    // t_print_bochs("SUCCESS %h\n", syscall_ret_high(task));

    // t_print_bochs(" -> SUCCESS\n");
}

void syscall_get_task_id(TaskDescriptor *task)
{
    syscall_return(task) = task->task_id;
}

static ReturnStr<std::pair<Process *, u32 /* permission mask */>> process_for_right(TaskDescriptor *current_task, u64 id)
{
    if (id == 0) {
        // Inherit
        assert(current_task->process);
        return std::make_pair(current_task->process, (u32)-1);
    } else if (id == (u64)-1)
        // Create new
        return std::make_pair<Process *, u32>(nullptr, (u32)-1);
    else
        // TODO: Process rights and so on...
        return Error(-ENOSYS);
}

void syscall_create_process(TaskDescriptor *task)
{
    u64 right_id = syscall_arg64(task, 0);
    auto process = process_for_right(task, right_id);
    if (!process) {
        syscall_error(task) = process.result;
        return;
    }

    if (!(process.val.second & RIGHT_PERMISSION_MANAGE)) {
        syscall_error(task) = -EPERM;
        return;
    }

    auto result = TaskDescriptor::create(process.val.first, TaskDescriptor::PrivilegeLevel::User);
    if (result) {
        syscall_return(task) = result->task_id;
    } else {
        syscall_error(task) = -ENOMEM;
    }
}

void syscall_start_process(TaskDescriptor *task)
{
    // TODO: Check permissions

    u64 pid     = syscall_arg64(task, 0);
    ulong start = syscall_arg(task, 1, 1);
    ulong arg1  = syscall_arg(task, 2, 1);
    ulong args[2];
    auto result = syscall_args_checked(task, 3, 1, 2, args);
    if (!result.success()) {
        syscall_error(task) = result.result;
        return;
    }
    if (!result.val) {
        return;
    }
    ulong arg2 = args[0];
    ulong arg3 = args[1];

    TaskDescriptor *t = get_task(pid);
    if (!t) {
        syscall_error(task) = -ESRCH;
        return;
    }

    Auto_Lock_Scope scope_sched_lock(t->sched_lock);

    // If the process is running, you can't start it again
    if (not t->is_uninited()) {
        syscall_error(task) = -EBUSY;
        return;
    }

    // Set entry
    t->set_entry_point(start);

    // Pass arguments
    t->regs.arg1() = arg1;
    t->regs.arg2() = arg2;
    t->regs.arg3() = arg3;

    syscall_return(task) = 0;

    // Init task
    t->init();
}

static ReturnStr<MemObjectRight *> mem_object_right(TaskDescriptor *task, u64 right_id)
{
    auto group = task->get_rights_namespace();
    if (!group)
        return Error(-ESRCH);

    auto right = group->atomic_get_right(right_id);
    if (!right)
        return Error(-ENOENT);

    if (!right->atomic_alive())
        return Error(-ENOENT);

    if (right->type() != RightType::MemObject)
        return Error(-EPERM);

    auto mem_object_right = static_cast<MemObjectRight *>(right);
    assert(mem_object_right->mem_object);
    return mem_object_right;
}

static ReturnStr<InterruptHandler *> interrupt_handler_for_right(TaskDescriptor *task, u64 right_id)
{
    auto group = task->get_rights_namespace();
    if (!group)
        return Error(-ESRCH);

    auto right = group->atomic_get_right(right_id);
    if (!right)
        return Error(-ENOENT);

    if (!right->atomic_alive())
        return Error(-ENOENT);

    if (right->type() != RightType::InterruptSource)
        return Error(-EPERM);

    auto interrupt_right = static_cast<IntSourceRight *>(right);
    assert(interrupt_right->parent_handler);
    
    return interrupt_right->parent_handler;
}

void syscall_load_executable(TaskDescriptor *task)
{
    // TODO: Check permissions

    u64 task_id   = syscall_arg64(task, 0);
    u64 object_id = syscall_arg64(task, 1);
    ulong args[1];
    auto memory_region = syscall_args_checked(task, 2, 2, 1, args);
    ulong flags        = syscall_flags(task);

    if (!memory_region.success()) {
        syscall_error(task) = memory_region.result;
        return;
    }
    if (!memory_region.val) {
        syscall_error(task) = -EINVAL;
        return;
    }

    void *move_region = (void *)args[0];

    TaskDescriptor *t = get_task(task_id);
    if (!t) {
        syscall_error(task) = -ESRCH;
        return;
    }

    // TODO: Check permissions here
    auto ret = mem_object_right(task, object_id);
    if (!ret.success()) {
        syscall_error(task) = ret.result;
        return;
    }
    auto object = std::move(ret.val->mem_object);
    assert(object);

    klib::string name;
    {
        Auto_Lock_Scope scope_lock(t->name_lock);
        name = t->name.clone();
        if (name.empty() && !t->name.empty()) {
            syscall_error(task) = -ENOMEM;
            return;
        }
    }

    // This is bad...
    auto b = [&]() -> ReturnStr<bool> {
        Auto_Lock_Scope scope_lock(t->sched_lock);

        if (t->status != TaskStatus::TASK_UNINIT)
            return Error(-EEXIST);

        if (t->page_table)
            return Error(-EEXIST);

        auto r = t->load_elf_into_memory(object);
        if (!r.success())
            return r.propagate();

        if (!r.val)
            // ELF can't be loaded immediately
            return false;

        auto [program_entry, phdr_tag, table] = std::move(*r.val);

        if (phdr_tag.phdr_addr == 0) {
            log::serial_logger.printf(
                "atomic_load_elf error -> phdr not mapped into the program's memory\n");
            return Error(-ENOEXEC);
        }

        auto stack = t->init_stack(table);

        if (!stack.success())
            return stack.propagate();

        auto [_, stack_desc] = stack.val;

        t->regs.program_counter() = program_entry;

        void *move_addr = nullptr;
        size_t move_size = 0;

        if (move_region) {
            auto r = task->page_table->atomic_transfer_region(table, move_region, nullptr, 0x3, false);
            if (!r.success())
                return r.propagate();

            move_addr = r.val.first;
            move_size = r.val.second;
        }

        // Push stack descriptor structure
        u64 size =
            sizeof(load_tag_stack_descriptor) + sizeof(load_tag_elf_phdr) + sizeof(load_tag_close);
        if (move_addr)
            size += sizeof(load_tag_userspace_tags);

        u64 current_offset = 0;

        pmos::containers::vector<u64> load_stack;
        if (!load_stack.resize(size / 8))
            return Error(-ENOMEM);

        load_tag_stack_descriptor *d = (load_tag_stack_descriptor *)&load_stack[current_offset / 8];
        *d                           = stack_desc;

        current_offset += sizeof(*d);

        memcpy((char *)(&load_stack[0]) + current_offset, (char *)&phdr_tag, sizeof(phdr_tag));
        current_offset += sizeof(phdr_tag);

        if (move_addr) {
            load_tag_userspace_tags *t = (load_tag_userspace_tags *)&load_stack[current_offset / 8];
            *t                    = {
                .header = LOAD_TAG_USERSPACE_TAGS_HEADER,
                .tags_address = (u64)move_addr,
                .memory_size = (u64)move_size,
            };

            current_offset += sizeof(*t);
        }

        load_tag_close *h = (load_tag_close *)&load_stack[current_offset / 8];
        *h                = {
                           .header = LOAD_TAG_CLOSE_HEADER,
        };

        const u64 page_mask = PAGE_SIZE - 1;
        const u64 tag_size_page = (size + page_mask) & ~page_mask;

        auto pos_p = table->atomic_create_normal_region(
            0, tag_size_page,
            paging::Page_Table::Protection::Readable | paging::Page_Table::Protection::Writeable,
            false, false, name + "_load_tags", 0, true);
        if (!pos_p.success())
            return pos_p.propagate();

        auto pos = pos_p.val->start_addr;

        auto b = table->atomic_copy_to_user(pos, &(load_stack[0]), size);
        if (!b.success())
            return b.propagate();

        if (!b.val)
            panic("Trying to block on page, but it's not implemented");
            //return false;

        auto result = t->register_page_table(table);
        if (result != 0)
            return Error(result);

        t->regs.arg1() = (ulong)pos;
        t->regs.arg2() = size;

        t->init();

        return true;
    }();

    if (!b.success()) {
        if (move_region)
            // Doesn't matter if this fails...
            task->page_table->atomic_delete_region(move_region);

        syscall_error(task) = b.result;
        return;
    }

    // Blocking is not implemented. Return error
    if (!b.val) {
        syscall_error(task) = -ENOSYS;
        return;
    }

    // TODO: This will race once blocking is to be implemented
    syscall_success(task);
}

void syscall_init_stack(TaskDescriptor *task)
{
    u64 pid   = syscall_arg64(task, 0);
    u64 esp = syscall_arg64(task, 1);

    // TODO: Check permissions

    TaskDescriptor *t = get_task(pid);
    if (!t) {
        syscall_error(task) = -ESRCH;
        return;
    }

    Auto_Lock_Scope scope_sched_lock(t->sched_lock);

    // If the process is running, you can't start it again
    if (not t->is_uninited()) {
        syscall_error(task) = -EBUSY;
        return;
    }

    if (esp == 0) { // If ESP == 0 use default kernel's stack policy
        auto result = t->init_stack();
        if (result.success()) {
            syscall_return(task) = std::get<0>(result.val);
        } else {
            syscall_error(task) = result.result;
        }
    } else {
        t->regs.stack_pointer() = esp;
        syscall_return(task)    = esp;
    }
}

void syscall_exit(TaskDescriptor *task)
{
    ulong arg1 = syscall_arg(task, 0, 0);
    ulong arg2 = syscall_arg(task, 1, 0);

    if (arg1) {
        serial_logger.printf("Kernel: syscall exit task %" PRIu64 " (%s) arg %lu %lu\n",
                             task->task_id, task->name.c_str(), arg1, arg2);
    }

    // serial_logger.printf("syscall exit task %li (%s) arg %x\n", task->task_id,
    // task->name.c_str(), arg1);
    task->ret_lo = arg1;

    syscall_success(task);
    // Kill the process
    task->atomic_kill(static_cast<i32>(arg1), arg2);
}

void syscall_kill_task(TaskDescriptor *task)
{
    u64 task_id = syscall_arg64(task, 0);

    TaskDescriptor *t = get_task(task_id);
    if (!t) {
        syscall_error(task) = -ESRCH;
        return;
    }

    syscall_success(task);
    t->atomic_kill(0, false);
}

void syscall_get_first_message(TaskDescriptor *current)
{
    current->set_continuation(syscall_get_first_message, TaskDescriptor::cancel_syscall);

    u64 port_id = syscall_arg64(current, 0);
    u64 message_id = syscall_arg64(current, 1);
    ulong args[2];
    auto get_result = syscall_args_checked(current, 2, 2, 2, args);
    if (!get_result.success()) {
        syscall_error(current) = get_result.result;
        return;
    }
    if (!get_result.val)
        return;

    auto flags = syscall_flags(current);

    auto port_result = current->get_port(port_id);
    if (!port_result.success()) {
        syscall_error(current) = port_result.result;
        return;
    }
    auto port = port_result.val;

    assert(port);
    GenericMessage *msg = nullptr;
    if (!message_id) {
        msg = port->atomic_get_front();
    } else {
        if (current->message_hint && current->message_hint->id == message_id && current->message_hint->parent_port == port)
            msg = current->message_hint;
        else {
            msg = port->atomic_get_message(message_id);
            if (msg)
                current->message_hint = msg;
        }
    }

    if (!msg) {
        syscall_error(current) = -EAGAIN;
        return;
    }

    auto result = msg->copy_to_user_buff((char *)args[0], args[1]);
    if (!result.success()) {
        syscall_error(current) = result.result;
        return;
    }

    if (not result.val)
        return;

    u64 reply_right_id = 0;
    if (!(flags & MSG_ARG_NOPOP)) {
        auto reply_right = msg->get_reply_right();
        if (reply_right)
            if ((!(flags & MSG_ARG_REJECT_RIGHT)) && reply_right) {
                auto group = current->get_rights_namespace();
                if (!group) {
                    syscall_error(current) = -ESRCH;
                    return;
                }

                reply_right_id = group->atomic_new_right_id();

                Auto_Lock_Scope l(reply_right->lock);
                if (reply_right->alive) {
                    Auto_Lock_Scope gl(group->rights_lock);

                    if (!group->atomic_alive()) {
                        syscall_error(current) = -ESRCH;
                        return;
                    }

                    reply_right->right_sender_id = reply_right_id;
                    group->rights.insert(reply_right);
                    reply_right->of_message   = false;
                    reply_right->parent_group = group;

                    msg->clear_reply_right();
                }
            }

        current->message_hint = nullptr;
        Auto_Lock_Scope scope_lock(port->lock);
        port->remove_message(msg);
    }

    syscall_success(current);
    syscall_return(current) = reply_right_id;
}

static void clear_filter(TaskDescriptor *task)
{
    task->set_port_blocked_by({});
    __atomic_store_n(&task->blocked_by, nullptr, __ATOMIC_RELAXED);
}

static void get_message_info_generic(TaskDescriptor *task, GenericMessage *msg, u64 message_struct)
{
    assert(msg);
    auto reply_right = msg->get_reply_right();
    bool holds_reply_right     = reply_right != nullptr;
    bool reply_right_send_many = false;
    if (holds_reply_right)
        reply_right_send_many = reply_right->type() == RightType::SendMany;

    unsigned flags_ = (holds_reply_right ? (unsigned)MESSAGE_FLAG_REPLY_RIGHT : 0) |
                    (reply_right_send_many ? (unsigned)MESSAGE_FLAG_REPLY_SEND_MANY : 0);

    auto const &rights = msg->get_rights();
    for (int i = 0; i < 4; ++i) {
        if (auto r = rights[i] ; r)
            flags_ |= r->type_as_int() << (16 + i*4);
    }

    assert(msg->get_id());

    u64 msg_struct_size     = sizeof(Message_Descriptor);
    Message_Descriptor desc = {
        .message_id         = msg->get_id(),
        .sender             = msg->sender_task_id(),
        .sender_process     = msg->sender_process_id(),
        .size               = msg->size(),
        .sent_with_right    = msg->sent_with_right(),
        .other_rights_count = (unsigned)msg->rights_count(),
        .flags              = flags_,
    };

    auto b = copy_to_user((char *)&desc, (char *)message_struct, msg_struct_size);
    if (!b.success()) [[unlikely]] {
        clear_filter(task);
        syscall_error(task) = b.result;
        return;
    }

    if (not b.val) [[unlikely]]
        return;

    task->message_hint = msg;
    clear_filter(task);
    syscall_success(task);   
}

auto cancel_get_message(TaskDescriptor *task, i64 error_code) -> void
{
    clear_filter(task);
    syscall_return(task) = error_code;
}

void syscall_get_message_info(TaskDescriptor *task)
{
    task->set_continuation(syscall_get_message_info, cancel_get_message);

    u64 portno           = syscall_arg64(task, 0);
    u64 right_id         = syscall_arg64(task, 1);
    ulong flags          = syscall_flags(task);

    auto result = task->get_port(portno);
    if (!result.success()) {
        syscall_error(task) = result.result;
        return;
    }
    auto port = result.val;

    auto msg = port->atomic_get_message_right(right_id);
    bool is_empty = !msg;
    if (is_empty && (flags & FLAG_NOBLOCK)) {
        syscall_error(task) = -EAGAIN;
        return;
    }

    if (is_empty) {
        if (!right_id)
            task->set_port_blocked_by({});
        else
            task->set_port_blocked_by(right_id);
        __atomic_store_n(&task->blocked_by, port, __ATOMIC_RELEASE);

        task->atomic_block_self(TaskDescriptor::SCHED_WAKE_PORT);

        if ((msg = port->atomic_get_message_right(right_id)))
            task->atomic_handle_unblock(TaskDescriptor::SCHED_WAKE_PORT);
        
        return;
    };
    __atomic_store_n(&task->blocked_by, nullptr, __ATOMIC_RELAXED);
    task->set_port_blocked_by({});

    ulong message_struct;
    auto get_result = syscall_arg_checked(task, 2, 2, message_struct);
    if (!get_result.success()) {
        clear_filter(task);
        syscall_error(task) = get_result.result;
        return;
    }
    if (!get_result.val)
        return;
    
    get_message_info_generic(task, msg, message_struct);
}

void syscall_select_message(TaskDescriptor *task)
{
    task->set_continuation(syscall_select_message, cancel_get_message);
    u64 portno = syscall_arg64(task, 0);
    ulong array_ptr = syscall_arg(task, 1, 1);
    ulong array_size = syscall_arg(task, 2, 1);
    auto flags = syscall_flags(task);
    
    auto result = task->get_port(portno);
    if (!result.success()) {
        syscall_error(task) = result.result;
        return;
    }
    auto port = result.val;

    if (array_size < 1 || SIZE_MAX / sizeof(u64) < array_size) {
        syscall_error(task) = -EINVAL;
        return;
    }

    TaskDescriptor::rights_filter pair{};
    if (auto i = std::get_if<TaskDescriptor::rights_filter>(&task->port_blocked_by); !i) {
        pmos::containers::vector<u64> right_ids;
        if (!right_ids.resize(array_size)) {
            syscall_error(task) = -ENOMEM;
            return;
        }

        auto b = copy_from_user(
            reinterpret_cast<char *>(right_ids.data()),
            reinterpret_cast<const char *>(array_ptr),
            array_size * sizeof(u64));
        if (!b.success()) {
            syscall_error(task) = b.result;
            return;
        }
        if (!b.val)
            return;

        std::sort(right_ids.begin(), right_ids.end(), [](u64 a, u64 b) { return a < b; });
        right_ids.erase(std::unique(right_ids.begin(), right_ids.end()), right_ids.end());

        if (right_ids.capacity()/right_ids.size() > 2)
            right_ids.shrink_to_fit();

        auto ptr = klib::make_shared<const pmos::containers::vector<u64>>(std::move(right_ids));
        if (!ptr) {
            syscall_error(task) = -ENOMEM;
            return;
        }
        bool exclude = flags & FLAG_EXCLUDE_RIGHTS;
        pair = std::make_pair(exclude, std::move(ptr));
        task->set_port_blocked_by(pair);
    } else {
        pair = *i;
    }

    auto msg = port->atomic_get_message(pair);
    if (!msg && (flags & FLAG_NOBLOCK)) {
        clear_filter(task);
        syscall_error(task) = -EAGAIN;
        return;
    }

    if (!msg) {
        __atomic_store_n(&task->blocked_by, port, __ATOMIC_RELEASE);

        task->atomic_block_self(TaskDescriptor::SCHED_WAKE_PORT);
        if ((msg = port->atomic_get_message(pair)))
            task->atomic_handle_unblock(TaskDescriptor::SCHED_WAKE_PORT);

        return;
    }

    ulong message_struct;
    auto get_result = syscall_arg_checked(task, 3, 1, message_struct);
    if (!get_result.success()) {
        clear_filter(task);
        syscall_error(task) = get_result.result;
        return;
    }
    if (!get_result.val)
        return;
    
    get_message_info_generic(task, msg, message_struct);
}

void syscall_set_attribute(TaskDescriptor *task)
{
    auto c = sched::get_cpu_struct();
    assert(task == c->current_task);

    u64 pid         = syscall_arg64(task, 0);
    ulong attribute = syscall_arg(task, 1, 1);
    ulong value     = syscall_arg(task, 2, 1);

    // TODO: Check persmissions

    // TODO: This is *very* x86-specific and is a bad idea in general

#if defined(__x86_64__) || defined(__i386__)
    TaskDescriptor *process = pid == 0 || pid == task->task_id ? task : get_task(pid);
    if (!process) {
        syscall_error(task) = -ESRCH;
        return;
    }

    switch (attribute) {
    case ATTR_ALLOW_PORT:
        // TODO: Make this granular, and use rights
        syscall_error(task) = process->get_io_permissions();
        break;

    case ATTR_DEBUG_SYSCALLS:
        process->attr.debug_syscalls = value;
        break;

    case 3: // ACPI sleep states' stuff
        if (process != task) {
            syscall_error(task) = -EINVAL;
            return;
        }

        syscall_return(task) = 0;

        c->to_restore_on_wakeup = klib::make_unique<Task_Regs>(task->regs);
        if (!c->to_restore_on_wakeup) {
            syscall_error(task) = -ENOMEM;
            return;
        }
        stop_cpus();
        task->page_table->unapply_cpu(get_cpu_struct());
        task->before_task_switch();
        task->regs.entry_type = 5;
        break;

    case 4: {
        auto result = acpi_wakeup_vec();
        if (!result.success()) {
            syscall_error(task) = result.result;
        } else {
            syscall_return(task) = result.val;
        }
    } break;

    case 5: { // Number of NVS entries
        // TODO: Remove magic numbers
        size_t count = 0;
        for (auto region: memory_map)
            count += region.type == MemoryRegionType::ACPINVS;

        syscall_return(task) = count;
    } break;

    case 6: { // Return NVS regions to userspace...
        pmos::containers::vector<MemoryRegion> nvs_regions;
        for (auto region: memory_map)
            if (region.type == MemoryRegionType::ACPINVS && !nvs_regions.push_back(region)) {
                syscall_error(task) = -ENOMEM;
                return;
            }

        char *user_ptr = reinterpret_cast<char *>(value);
        syscall_success(task);
        auto copy_result = copy_to_user((char *)&nvs_regions[0], user_ptr,
                                        sizeof(nvs_regions[0]) * nvs_regions.size());
        if (!copy_result.success()) {
            syscall_error(task) = copy_result.result;
            return;
        }

        if (!copy_result.val)
            return;
    } break;

    case 7:
        syscall_success(task);
        deactivate_page_table();
        __asm__ volatile("wbinvd");
        break;
    case 8:
        // Disable interrupts
    case 9:
        // Enable interrupts
        // TODO...
        break;

    default:
        syscall_error(task) = -ENOTSUP;
        break;
    }
#else
    syscall_error(task) = -ENOSYS;
#endif
}

void syscall_configure_system(TaskDescriptor *task) // u64 type, u64 arg1, u64 arg2, u64, u64, u64
{
    ulong type    = syscall_arg(task, 0, 0);
    // TODO: Check permissions

    switch (type) {
        // case SYS_CONF_LAPIC:
        //      syscall_ret_high(get_current_task()) = lapic_configure(arg1, arg2);
        //     break;

        // case SYS_CONF_CPU:
        //     syscall_ret_high(get_current_task()) = cpu_configure(arg1, arg2);
        //     break;

        // case SYS_CONF_SLEEP10:
        //     pit_sleep_100us(arg1);
        //     break;

    default:
        syscall_error(task) = -ENOSYS;
        break;
    };
}

void syscall_set_priority(TaskDescriptor *current_task)
{
    ulong priority = syscall_arg(current_task, 0, 0);

    // SUCCESS will be overriden on error
    syscall_success(current_task);

    if (priority >= sched_queues_levels) {
        syscall_error(current_task) = -ENOTSUP;
        return;
    }

    {
        Auto_Lock_Scope lock(current_task->sched_lock);
        current_task->priority = priority;
    }

    reschedule();
}

void syscall_get_lapic_id(TaskDescriptor *current_task)
{
    ulong cpu_id      = syscall_arg(current_task, 0, 0);
#if defined(__x86_64__) || defined(__i386__)

    CPU_Info *i;
    if (cpu_id == 0) {
        i = sched::get_cpu_struct();
    } else if (cpu_id > cpus.size()) {
        syscall_error(current_task) = -ENOENT;
        return;
    } else
        i = cpus[cpu_id - 1];

    // TODO: Store lapic_id withouth shifting it
    syscall_return(current_task) = i->lapic_id;

#else
    // Not available on RISC-V
    // TODO: This should be hart id
    // syscall_ret_high(get_current_task()) = sched::get_cpu_struct()->lapic_id;
    syscall_error(current_task) = -ENOSYS;
#endif
}

void syscall_set_task_name(TaskDescriptor *current)
{
    auto pid      = syscall_arg64(current, 0);
    auto string = syscall_arg(current, 1, 1);
    auto length = syscall_arg(current, 2, 1);

    if (!current->continuation_func) {
        current->set_continuation(syscall_set_task_name, nullptr);
    }

    task_ptr t = get_task(pid);
    if (!t) {
        syscall_error(current) = -ESRCH;
        return;
    }

    klib::string name(length, 0);
    auto b = copy_from_user((char *)name.data(), (char *)string, length);
    if (!b.success()) {
        syscall_error(current) = b.result;
        return;
    }

    if (!b.val)
        return;

    Auto_Lock_Scope scope_lock(t->name_lock);
    t->name.swap(name);

    syscall_success(current);
}

void syscall_create_port(TaskDescriptor *task)
{
    u64 owner = syscall_arg64(task, 0);

    // TODO: Check permissions

    TaskDescriptor *t;

    if (owner == 0 or task->task_id == owner) {
        t = task;
    } else {
        t = get_task(owner);
    }
    if (!t) {
        syscall_error(task) = -ESRCH;
        return;
    }

    auto new_port = Port::atomic_create_port(t);
    if (!new_port) {
        syscall_error(task) = -ENOMEM;
        return;
    }

    // serial_logger.printf("syscall_create_port: task %li (%s) created port %lx\n", task->task_id,
    //                      task->name.c_str(), new_port->portno);

    syscall_return(task) = new_port->portno;
}

void syscall_set_interrupt(TaskDescriptor *task)
{
    auto c               = sched::get_cpu_struct();
    assert(task == c->current_task);

    u64 right   = syscall_arg64(task, 0);
    u64 port    = syscall_arg64(task, 1);

    auto result = task->get_port(port);
    if (!result.success()) {
        syscall_error(task) = result.result;
        return;
    }
    auto port_ptr = result.val;

    auto handler = interrupt_handler_for_right(task, right);
    if (!handler.success()) {
        syscall_error(task) = handler.result;
        return;
    }

    auto receive_right = IntNotificationRight::create_for_port(handler.val, port_ptr);
    if (!receive_right) {
        syscall_error(task) = receive_right.result;
        return;
    }

    syscall_return(task) = receive_right.val->right_parent_id;
}

void syscall_get_interrupt_info(TaskDescriptor *task)
{
    auto c = sched::get_cpu_struct();
    assert(task == c->current_task);

    u64 right = syscall_arg64(task, 0);

    auto handler = interrupt_handler_for_right(task, right);
    if (!handler) {
        syscall_error(task) = handler.result;
        return;
    }

    assert(handler.val->parent_cpu);

    syscall_return(task) = handler.val->parent_cpu->cpu_id + 1;
}

void syscall_complete_interrupt(TaskDescriptor *task)
{
    auto c = sched::get_cpu_struct();
    assert(task == c->current_task);

    u64 port = syscall_arg64(task, 0);
    u64 right_id = syscall_arg64(task, 1);

    auto result = task->get_port(port);
    if (!result.success()) {
        syscall_error(task) = result.result;
        return;
    }
    auto port_ptr = result.val;

    auto right = port_ptr->atomic_get_right(right_id);
    if (!right) {
        syscall_error(task) = -ENOENT;
        return;
    }

    if (right->receive_type() != RightType::InterruptNotification) {
        syscall_error(task) = -EBADF;
        return;
    }
    auto notification_right = static_cast<IntNotificationRight *>(right);

    syscall_error(task) = notification_right->complete();
}

void syscall_set_log_port(TaskDescriptor *task)
{
    u64 port    = syscall_arg64(task, 0);
    ulong flags = syscall_flags(task);

    Port *port_ptr = Port::atomic_get_port(port);
    if (not port_ptr) {
        syscall_error(task) = -ENOENT;
        return;
    }

    // TODO: Error checking?
    global_logger.set_port(port_ptr, flags);
    syscall_success(task);
}

void syscall_create_normal_region(TaskDescriptor *current)
{
    current->set_continuation(syscall_create_normal_region, nullptr);
    
    u64 page_table_id = syscall_arg64(current, 0);
    u64 addr_start    = syscall_arg64(current, 1);
    u64 size;
    auto size_result = syscall_arg64_checked(current, 2, size);
    if (!size_result.success()) {
        syscall_error(current) = size_result.result;
        return;
    }
    if (!size_result.val) {
        return;
    }

    ulong access     = syscall_flags(current);

    // serial_logger.printf("syscall_create_normal_region: task %li (%s) page_table_id %li addr_start %lx size %lx access %lx\n",
    //                      current->task_id, current->name.c_str(), page_table_id, addr_start, size, access);

    klib::shared_ptr<Page_Table> page_table = page_table_id == 0
                                             ? current->page_table
                                             : Page_Table::get_page_table(page_table_id);
                                             
    if (!page_table) {
        syscall_error(current) = -ENOENT;
            return;
    }

    // Syscall must be page aligned
    if (addr_start & 07777 or size & 07777) {
        syscall_error(current) = -EINVAL;
        return;
    }

    klib::string region_name("anonymous region");

    auto result = page_table->atomic_create_normal_region(
        (void *)addr_start, size, access & 0x07, access & 0x08, access & 0x10,
        klib::move(region_name), 0, access & 0x20);
    if (!result.success()) {
        syscall_error(current) = result.result;
    } else {
        syscall_return(current) = (ulong)result.val->start_addr;
    }
}

void syscall_create_phys_map_region(TaskDescriptor *current)
{
    u64 pid                 = syscall_arg64(current, 0);
    u64 phys_addr           = syscall_arg64(current, 1);

    ulong args[2];
    {
        auto result = syscall_args_checked(current, 2, 2, 2, args);
        if (!result.success()) {
            syscall_error(current) = result.result;
            return;
        }
        if (!result.val) {
            return;
        }
    }
    ulong addr_start = args[0];
    ulong size       = args[1];
    ulong access     = syscall_flags(current);

    TaskDescriptor *dest_task = nullptr;

    if (pid == 0 or current->task_id == pid)
        dest_task = current;

    if (not dest_task)
        dest_task = get_task(pid);

    if (not dest_task) {
        syscall_error(current) = -ESRCH;
        return;
    }

    // Syscall must be page aligned
    if ((addr_start & 07777) or (size & 07777) or (phys_addr & 07777)) {
        syscall_error(current) = -EINVAL;
        return;
    }

    auto type = Phys_Mapped_Region::type_from_syscall_flags(access);

    auto result = dest_task->page_table->atomic_create_phys_region(
        (void *)addr_start, size, access & 0x07, access & 0x08, klib::string(), phys_addr, type);
    if (!result.success()) {
        syscall_error(current) = result.result;
    } else {
        syscall_return(current) = (ulong)result.val->start_addr;
    }
}

void syscall_get_page_table(TaskDescriptor *current)
{
    u64 pid = syscall_arg64(current, 0);

    syscall_success(current);

    TaskDescriptor *target {};

    if (pid == 0 or current->task_id == pid)
        target = current;
    else
        target = get_task(pid);

    if (not target) {
        syscall_error(current) = -ESRCH;
        return;
    }

    Auto_Lock_Scope target_lock(target->sched_lock);

    if (not target->page_table) {
        syscall_error(current) = -ENOENT;
        return;
    }

    syscall_return(current) = target->page_table->id;
}

// TODO: This should be renamed, as %fs and %gs segments are x86-64 specific thing, used to hold
// thread-local storage and stuff. Other architectures also store thread and global pointers
// somewhere, so this syscall is essentially that
void syscall_set_segment(TaskDescriptor *current)
{
    TaskDescriptor *target {};

    u64 pid            = syscall_arg64(current, 0);
    ulong segment_type = syscall_arg(current, 1, 1);
    ulong ptr          = syscall_arg(current, 2, 1);

    if (pid == 0 or current->task_id == pid)
        target = current;
    else
        target = get_task(pid);

    if (not target) {
        syscall_error(current) = -ESRCH;
        return;
    }

#ifdef __x86_64__
    if (target == current)
        save_segments(target);
#endif

    switch (segment_type) {
    case 1:
        // TODO: Make segments and registers consistent
        target->regs.thread_pointer() = ptr;
        break;
#if defined(__x86_64__) || defined(__i386__)
    case 2:
        target->regs.global_pointer() = ptr;
        break;
#endif
    case 3: {
        auto b = copy_from_user((char *)&target->regs, (char *)ptr, sizeof(target->regs));
        if (!b.success()) {
            syscall_error(current) = b.result;
            return;
        }

        if (not b.val)
            panic("Blocking not implemented");
        break;
    }
    default:
        syscall_error(current) = -ENOTSUP;
        return;
    }

#if defined(__x86_64__) || defined(__i386__)
    if (target == current)
        restore_segments(target);
#endif
    syscall_success(current);
}

void syscall_get_segment(TaskDescriptor *current)
{
    u64 pid            = syscall_arg64(current, 0);
    ulong segment_type = syscall_arg(current, 1, 1);
    ulong ptr          = syscall_arg(current, 2, 1);

    syscall_success(current);

    TaskDescriptor *target {};
    u64 segment = 0;

    if (pid == 0 or current->task_id == pid)
        target = current;
    else
        target = get_task(pid);

    if (not target) {
        syscall_error(current) = -ESRCH;
        return;
    }

    switch (segment_type) {
    case 1: {
        segment = target->regs.thread_pointer();
        auto b =
            copy_to_user((char *)&segment, (char *)ptr, sizeof(segment));
        if (!b.success()) {
            syscall_error(current) = b.result;
            return;
        }

        if (not b.val)
            panic("Blocking not implemented");
        break;
    }
    // case 2: {
    //     segment = target->regs.global_pointer();
    //     auto b =
    //         copy_to_user((char *)&current->regs.global_pointer(), (char *)ptr, sizeof(segment));
    //     if (!b.success()) {
    //         syscall_error(current) = b.result;
    //         return;
    //     }

    //     if (not b.val)
    //         return;
    //     break;
    // }
    case 3: {
        // This is very bad (it overwrites user memory that is not supposed to be)...
        auto b = copy_to_user((char *)&target->regs, (char *)ptr, sizeof(target->regs));
        if (!b.success()) {
            syscall_error(current) = b.result;
            return;
        }

        if (not b.val)
            panic("Blocking not implemented");
        break;
    }
    default:
        syscall_error(current) = -ENOTSUP;
        return;
    }
}

void syscall_transfer_region(TaskDescriptor *current)
{
    u64 to_page_table = syscall_arg64(current, 0);
    u64 dest          = syscall_arg64(current, 1);
    ulong region;
    ulong flags       = syscall_flags(current);

    auto r = syscall_args_checked(current, 2, 2, 1, &region);
    if (!r.success()) {
        syscall_error(current) = r.result;
        return;
    }

    if (!r.val)
        panic("Blocking not implemented");

    auto pt = Page_Table::get_page_table(to_page_table);
    if (!pt) {
        syscall_error(current) = -ENOENT;
        return;
    }

    bool fixed = flags & 0x08;

    const auto result =
        current->page_table->atomic_transfer_region(pt, (void *)region, (void *)dest, flags, fixed);
    if (!result.success()) {
        syscall_error(current) = result.result;
        return;
    }

    syscall_return(current) = (ulong)result.val.first;
}

void syscall_assign_page_table(TaskDescriptor *current)
{
    u64 pid        = syscall_arg64(current, 0);
    u64 page_table = syscall_arg64(current, 1);
    ulong flags    = syscall_flags(current);

    TaskDescriptor *dest = get_task(pid);
    if (!dest) {
        syscall_error(current) = -ESRCH;
        return;
    }

    syscall_success(current);

    switch (flags & 0xffff) {
    case 1: { // PAGE_TABLE_CREATE
        int table_flags = 0;
#ifdef __x86_64__
        unsigned architecture = flags >> 16;
        if (architecture == EM_386 || (!architecture && current->is_32bit())) {
            table_flags |= paging::FLAG_32BIT;
        } else if (architecture && architecture != EM_X86_64) {
            syscall_error(current) = -ENOTSUP;
            return;
        }
#endif
        auto result = dest->create_new_page_table(table_flags);
        if (result) {
            syscall_error(current) = result;
        } else {
            syscall_return(current) = dest->page_table->id;
        }
        break;
    }
    case 2: // PAGE_TABLE_ASSIGN
    {
        klib::shared_ptr<Page_Table> t;
        if (page_table == 0 or page_table == current->page_table->id)
            t = current->page_table;
        else
            t = Page_Table::get_page_table(page_table);

        if (!t) {
            syscall_error(current) = -ENOENT;
            return;
        }

        auto result =
            dest->atomic_register_page_table(klib::forward<klib::shared_ptr<Page_Table>>(t));
        if (result) {
            syscall_error(current) = result;
            return;
        } else {
            syscall_return(current) = dest->page_table->id;
        }
        break;
    }
    case 3: // PAGE_TABLE_CLONE
    {
        klib::shared_ptr<Page_Table> t = current->page_table->create_clone();
        auto result =
            dest->atomic_register_page_table(klib::forward<klib::shared_ptr<Page_Table>>(t));
        if (result) {
            syscall_error(current) = result;
        } else {
            syscall_return(current) = dest->page_table->id;
        }
        break;
    }
    default:
        syscall_error(current) = -ENOTSUP;
        break;
    }
}

void syscall_create_mem_object(TaskDescriptor *current_task)
{
    u64 size_bytes = syscall_arg64(current_task, 0);
    ulong flags      = syscall_flags(current_task);

    // Syscall must be page aligned
    if (size_bytes & (PAGE_SIZE - 1)) {
        syscall_error(current_task) = -EINVAL;
        return;
    }

    auto group = current_task->get_rights_namespace();
    if (!group) {
        syscall_error(current_task) = -ESRCH;
        return;
    }

    unsigned object_flags = 0;
    if (flags & CREATE_FLAG_DMA)
        object_flags |= Mem_Object::FLAG_DMA;
    if (flags & CREATE_FLAG_ALLOW_DISCONTINUOUS)
        object_flags |= Mem_Object::FLAG_ALLOW_DISCONTINUOUS;   

    const auto size_pages    = size_bytes / PAGE_SIZE;
    const auto ptr = Mem_Object::create(size_pages, object_flags);
    if (!ptr) {
        syscall_error(current_task) = -ENOMEM;
        return;
    }
    
    auto right = MemObjectRight::create_for_group(klib::move(ptr), group);
    if (!right.success()) {
        syscall_error(current_task) = right.result;
        return;
    }

    assert(right.val);

    // This is kinda maybe not great, since someone might snatch the right
    // in here, and the ID would change (and be leaked), but it doesn't look like a big deal,
    // and it would be userspace's fault anyway...

    // On a separate note, senser_id is like not the best name for this??
    // (I know this is me talking to myself, but it would be fun to read in the future)
    syscall_return(current_task) = right.val->right_sender_id;
}

static unsigned mask_for_access(ulong access)
{
    u32 mask = 0;
    if (access & 0x1)
        mask |= RIGHT_PERMISSION_READ;
    if (access & 0x2 && !(access & 0x20)) // CoW removes write access
        mask |= RIGHT_PERMISSION_WRITE;
    if (access & 0x4)
        mask |= RIGHT_PERMISSION_EXECUTE;

    return mask;
}

void syscall_map_mem_object(TaskDescriptor *current_task)
{
    map_mem_object_param_t params = {};

    ulong ptr = syscall_arg(current_task, 0, 0);
    auto result = copy_from_user((char *)&params, (const char *)ptr, sizeof(params));
    if (!result.success()) {
        serial_logger.printf("Result %" PRId64 "\n", result.result);
        syscall_error(current_task) = result.result;
        return;
    }
    if (!result.val)
        panic("blocking not implemented");

    u64 page_table_id = params.page_table_id;
    u64 object_right =     params.object_right;
    ulong access =      params.access_flags;
    u64 object_offset_bytes = params.offset_object;
    ulong size_bytes = params.size;
    ulong addr_start = params.addr_start_uint;
    ulong object_size = params.object_size;

    // serial_logger.printf("map_mem_object page_table_id %li object_id %li access %lx object_offset_bytes %lx size_bytes %lx addr_start %lx object_size %lx\n",
                        //  page_table_id, object_right, access, object_offset_bytes, size_bytes, addr_start, object_size);

    klib::shared_ptr<Page_Table> table = page_table_id == 0
                                             ? current_task->page_table
                                             : Page_Table::get_page_table(page_table_id);

    if (!table) {
        syscall_error(current_task) = -ENOENT;
        return;
    }

    if ((size_bytes == 0) or ((size_bytes & (PAGE_SIZE - 1)) != 0)) {
        syscall_error(current_task) = -EINVAL;
        return;
    }

    auto obj_res = mem_object_right(current_task, object_right);
    if (!obj_res.success()) {
        syscall_error(current_task) = obj_res.result;
        return;
    }
    auto right = obj_res.val;

    auto mask = mask_for_access(access);
    if (mask & ~right->atomic_get_permissions_mask()) {
        syscall_error(current_task) = -EPERM;
        return; 
    }

    auto object = right->mem_object;
    assert(object);

    if (object->is_anonymous()) {
        syscall_error(current_task) = -EPERM;
        return;
    }

    auto res = table->atomic_create_mem_object_region((void *)addr_start, size_bytes, access & 0x7,
                                                      access & 0x8, "object map", object,
                                                      access & 0x20, object_offset_bytes, object_size);

    if (!res.success()) {
        syscall_error(current_task) = res.result;
        return;
    }

    syscall_return(current_task) = (ulong)res.val->start_addr;
}

void syscall_delete_region(TaskDescriptor *current_task)
{
    u64 tid            = syscall_arg64(current_task, 0);
    ulong region_start = syscall_arg(current_task, 1, 1);

    syscall_success(current_task);

    // 0 is TASK_ID_SELF
    const auto task = tid == 0 ? sched::get_cpu_struct()->current_task : get_task(tid);
    if (!task) {
        syscall_error(current_task) = -ESRCH;
        return;
    }

    {
        Auto_Lock_Scope lock(task->sched_lock);
        if (task->is_uninited()) {
            syscall_error(current_task) = -EBUSY;
            return;
        }
    }

    const auto &page_table = task->page_table;

    // TODO: Contemplate about adding a check to see if it's inside the kernels address space

    // TODO: This is completely untested and knowing me is probably utterly broken
    page_table->atomic_delete_region((void *)region_start);
}

void syscall_unmap_range(TaskDescriptor *current_task)
{
    current_task->set_continuation(syscall_unmap_range, nullptr);

    u64 page_table_id = syscall_arg64(current_task, 0);
    u64 addr_start    = syscall_arg64(current_task, 1);
    u64 size;
    auto result    = syscall_arg64_checked(current_task, 2, size);
    if (!result) {
        syscall_error(current_task) = result.result;
        return;
    }
    if (!result.val)
        return;

    klib::shared_ptr<Page_Table> page_table = page_table_id == 0
                                             ? current_task->page_table
                                             : Page_Table::get_page_table(page_table_id);
                                             
    if (!page_table) {
        syscall_error(current_task) = -ENOENT;
        return;
    }

    // Maybe EINVAL if unaligned?
    auto offset             = addr_start & (PAGE_SIZE - 1);
    auto addr_start_aligned = addr_start - offset;
    auto size_aligned       = (size + offset + PAGE_SIZE - 1) & ~ulong(PAGE_SIZE - 1);

    syscall_error(current_task) =
        page_table->atomic_release_in_range((void *)addr_start_aligned, size_aligned);
}

void syscall_remove_from_task_group(TaskDescriptor *current_task)
{
    u64 pid   = syscall_arg64(current_task, 0);
    u64 group = syscall_arg64(current_task, 1);

    const auto task = pid == 0 ? get_current_task() : get_task(pid);
    if (!task) {
        syscall_error(current_task) = -ESRCH;
        return;
    }

    const auto group_ptr = TaskGroup::get_task_group(group);
    if (!group_ptr) {
        syscall_error(current_task) = -ENOENT;
        return;
    }

    syscall_error(current_task) = group_ptr->atomic_remove_task(task);
}

void syscall_create_task_group(TaskDescriptor *current_task)
{
    const auto g = TaskGroup::create_for_task(current_task);

    if (g.success())
        syscall_return(current_task) = g.val->get_id();
    else
        syscall_error(current_task) = g.result;
}

void syscall_is_in_task_group(TaskDescriptor *current_task)
{
    u64 pid   = syscall_arg64(current_task, 0);
    u64 group = syscall_arg64(current_task, 1);

    const u64 current_pid = pid == 0 ? get_current_task()->task_id : pid;
    const auto group_ptr  = TaskGroup::get_task_group(group);
    if (!group_ptr) {
        syscall_error(current_task) = -ENOENT;
        return;
    }

    const bool has_task          = group_ptr->atomic_has_task(current_pid);
    syscall_return(current_task) = has_task;
}

ReturnStr<std::pair<TaskGroup *, u32 /* mask */>> get_group_by_right(TaskDescriptor *current, u64 right_id)
{
    assert(current);
    auto group = current->get_rights_namespace();
    if (!group)
        return Error(-ESRCH);

    if (right_id == 0) {
        return std::pair<TaskGroup *, u32>(group, (u32)-1);
    }

    auto right = group->atomic_get_right(right_id);
    if (!right)
        return Error(-ENOENT);

    if (right->type() != RightType::TaskGroup)
        return Error(-EINVAL);

    auto group_right = static_cast<TaskGroupRight *>(right);
    Auto_Lock_Scope lock(group_right->lock);
    if (!group_right->alive)
        return Error(-ENOENT);

    assert(group_right->group);
    return std::pair{group_right->group, group_right->permissions_mask};
}

void syscall_add_to_task_group(TaskDescriptor *current_task)
{
    u64 pid   = syscall_arg64(current_task, 0);
    u64 group = syscall_arg64(current_task, 1);
    auto flags = syscall_flags(current_task);

    const auto task = pid == 0 ? current_task : get_task(pid);
    if (!task) {
        syscall_error(current_task) = -ESRCH;
        return;
    }

    TaskGroup *group_ptr;
    if (flags & 0x1) {
        auto group_result = get_group_by_right(task, group);
        if (!group_result.success()) {
            syscall_error(current_task) = group_result.result;
            return;
        }

        // TODO: Check permission mask...

        group_ptr = group_result.val.first;
    } else {
        // TODO: Add permissions or whatever
        group_ptr = TaskGroup::get_task_group(group);
    }

    if (!group_ptr) {
        syscall_error(current_task) = -ENOENT;
        return;
    }

    auto result = group_ptr->atomic_register_task(task);
    if (result) {
        syscall_error(current_task) = result;
    } else {
        syscall_return(current_task) = group_ptr->get_id();
    }
}

void syscall_set_notify_mask(TaskDescriptor *current_task)
{
    u64 task_group = syscall_arg64(current_task, 0);
    u64 port_id    = syscall_arg64(current_task, 1);
    ulong new_mask;
    {
        auto result = syscall_args_checked(current_task, 2, 2, 1, &new_mask);
        if (!result.success()) {
            syscall_error(current_task) = result.result;
            return;
        }
        if (!result.val)
            return;
    }
    ulong flags = syscall_flags(current_task);

    const auto group = TaskGroup::get_task_group(task_group);
    if (!group) {
        syscall_error(current_task) = -ENOENT;
        return;
    }

    const auto port = Port::atomic_get_port(port_id);
    if (!port) {
        syscall_error(current_task) = -ENOENT;
        return;
    }

    auto old_mask = group->atomic_change_notifier_mask(port, new_mask, flags);
    if (!old_mask.success()) {
        syscall_error(current_task) = old_mask.result;
    } else {
        syscall_return(current_task) = old_mask.val;
    }
}

void syscall_set_affinity(TaskDescriptor *current_task)
{
    const auto current_cpu = sched::get_cpu_struct();
    assert(current_task == current_cpu->current_task);

    auto pid          = syscall_arg64(current_task, 0);
    uint32_t affinity = syscall_arg(current_task, 1, 1);
    ulong flags       = syscall_flags(current_task);

    const auto task = pid == 0 ? current_task : get_task(pid);
    if (!task) {
        syscall_error(current_task) = -ESRCH;
        return;
    }

    const auto cpu       = affinity == (u32)(-1) ? current_cpu->cpu_id + 1 : affinity;
    const auto cpu_count = get_cpu_count();
    if (cpu > cpu_count) {
        syscall_error(current_task) = -EINVAL;
        return;
    }

    if (task != current_task) {
        Auto_Lock_Scope lock(task->sched_lock);
        if (task->status != TaskStatus::TASK_PAUSED) {
            syscall_error(current_task) = -EBUSY;
            return;
        }

        if (not task->can_be_rebound()) {
            syscall_error(current_task) = -EPERM;
            return;
        }

        syscall_return(current_task) = task->cpu_affinity;
        task->cpu_affinity           = cpu;
    } else {
        if (not task->can_be_rebound()) {
            syscall_return(current_task) = -EPERM;
            return;
        }

        if (cpu != 0 && cpu != (current_cpu->cpu_id + 1)) {
            syscall_success(current_task);
            find_new_process();

            {
                Auto_Lock_Scope lock(task->sched_lock);
                syscall_return(task) = task->cpu_affinity;
                task->cpu_affinity   = cpu;
                push_ready(task);
            }

            auto remote_cpu = cpus[cpu - 1];
            assert(remote_cpu->cpu_id == cpu - 1);
            if (remote_cpu->current_task_priority > task->priority)
                remote_cpu->ipi_reschedule();
        } else {
            Auto_Lock_Scope lock(task->sched_lock);
            syscall_return(current_task) = task->cpu_affinity;
            task->cpu_affinity           = cpu;
        }
    }

    // serial_logger.printf("Task %d (%s) affinity set to %d\n", task->task_id, task->name.c_str(), cpu);

    reschedule();
}

void syscall_yield(TaskDescriptor *current_task)
{
    syscall_success(current_task);
    reschedule();
}

void syscall_get_time(TaskDescriptor *current_task)
{
    ulong mode = syscall_arg(current_task, 0, 0);

    switch (mode) {
    case CLOCK_MONOTONIC:
        syscall_return(current_task) = get_ns_since_bootup();
        break;
    case CLOCK_REALTIME:
        syscall_return(current_task) = unix_time_bootup * 1000000000 + get_ns_since_bootup();
        break;
    default:
        syscall_error(current_task) = -ENOTSUP;
        break;
    }
}

void syscall_system_info(TaskDescriptor *current_task)
{
    ulong param = syscall_arg(current_task, 0, 0);

    switch (param) {
    case SYSINFO_NPROCS:
    case SYSINFO_NPROCS_CONF:
        syscall_return(current_task) = get_cpu_count();
        break;
    default:
        syscall_error(current_task) = -ENOTSUP;
        break;
    }
}

void syscall_pause_task(TaskDescriptor *current_task)
{
    u64 task_id = syscall_arg64(current_task, 0);

    const auto task = task_id == 0 ? current_task : get_task(task_id);
    if (!task) {
        syscall_error(current_task) = -ESRCH;
        return;
    }

    if (task->is_kernel_task()) {
        syscall_error(current_task) = -EPERM;
    }

    Auto_Lock_Scope lock(task->sched_lock);
    // TODO: Handle dying tasks

    switch (task->status) {
    case TaskStatus::TASK_RUNNING: {
        if (current_task == task) {
            task->status = TaskStatus::TASK_PAUSED;

            syscall_success(current_task);

            task->parent_queue = &paused;
            {
                Auto_Lock_Scope lock(paused.lock);
                paused.push_back(task);
            }
            find_new_process();
        } else {
            panic("panic()");
            // {
            //     Auto_Lock_Scope lock(current_task->sched_lock);
            //     if (current_task->status == TaskStatus::TASK_DYING) {
            //         syscall_error(current_task) = -ESRCH;
            //         return;
            //     }

            //     current_task->request_repeat_syscall();

            //     current_task->status       = TaskStatus::TASK_BLOCKED;
            //     current_task->blocked_by   = nullptr;
            //     current_task->parent_queue = &task->waiting_to_pause;
            //     {
            //         Auto_Lock_Scope lock(task->waiting_to_pause.lock);
            //         task->waiting_to_pause.push_back(current_task);
            //     }
            //     find_new_process();
            // }

            // __atomic_or_fetch(&task->sched_pending_mask, TaskDescriptor::SCHED_PENDING_PAUSE,
            //                   __ATOMIC_RELEASE);
            // // TODO: IPI other CPU
        }
        break;
    }
    case TaskStatus::TASK_PAUSED:
        syscall_success(current_task);
        return;
    case TaskStatus::TASK_READY: {
        task->status = TaskStatus::TASK_PAUSED;
        task->parent_queue->atomic_erase(task);

        syscall_success(current_task);

        task->parent_queue = &paused;
        Auto_Lock_Scope lock(paused.lock);
        paused.push_back(task);
        break;
    }
    case TaskStatus::TASK_UNINIT:
        syscall_error(current_task) = -EINVAL;
        return;
    case TaskStatus::TASK_SPECIAL:
        syscall_error(current_task) = -EPERM;
        return;
    case TaskStatus::TASK_DEAD:
        syscall_error(current_task) = -ESRCH;
        return;
    case TaskStatus::TASK_BLOCKED: {
        task->status = TaskStatus::TASK_PAUSED;
        task->parent_queue->atomic_erase(task);

        syscall_success(current_task);

        task->parent_queue = &paused;
        Auto_Lock_Scope lock(paused.lock);
        paused.push_back(task);
        break;
    }
    }
}

void syscall_resume_task(TaskDescriptor *current_task)
{
    // TODO: Start task syscall is redundant
    auto task_id            = syscall_arg64(current_task, 0);

    const auto task = get_task(task_id);
    if (!task) {
        syscall_error(current_task) = -ESRCH;
        return;
    }

    Auto_Lock_Scope lock(task->sched_lock);
    syscall_success(current_task);

    if (task->is_uninited() or task->status == TaskStatus::TASK_PAUSED)
        task->init();
    else if (task->status != TaskStatus::TASK_RUNNING) {
        syscall_error(current_task) = -EBUSY;
        return;
    }
}

void syscall_get_page_address(TaskDescriptor *current_task)
{
    auto task_id      = syscall_arg64(current_task, 0);
    auto page_base    = syscall_arg(current_task, 1, 1);
    auto flags        = syscall_flags(current_task);

    if (page_base & (PAGE_SIZE - 1)) {
        syscall_error(current_task) = -EINVAL;
        return;
    }

    auto task = task_id == 0 ? get_current_task() : get_task(task_id);
    if (!task) {
        syscall_error(current_task) = -ESRCH;
        return;
    }

    if (task->status == TaskStatus::TASK_UNINIT) {
        syscall_error(current_task) = -EBUSY;
        return;
    }

    auto table = task->page_table;
    assert(table);

    current_task->set_continuation(syscall_get_page_address); 

    Auto_Lock_Scope lock(table->lock);

    auto b = table->prepare_user_page((void *)page_base, 0);
    if (!b.success()) {
        syscall_error(task) = b.result;
        return;
    }

    if (not b.val)
        return;

    syscall_return(task) = b.val.page_addr;
}

void syscall_get_page_address_from_object(TaskDescriptor *current_task)
{
    auto object_id    = syscall_arg64(current_task, 0);
    auto offset       = syscall_arg64(current_task, 1);
    // auto flags        = syscall_flags(current_task);

    // TODO: Think about permissions for this
    auto ret = mem_object_right(current_task, object_id);
    if (!ret.success()) {
        syscall_error(current_task) = ret.result;
        return;
    }
    assert(ret.val);
    auto object = ret.val->mem_object;

    if (object->is_anonymous()) {
        syscall_error(current_task) = -EPERM;
        return;
    }

    auto page = object->atomic_request_page(offset, true, false);
    if (!page.success()) {
        syscall_error(current_task) = page.result;
        return;
    }

    if (!page.val) {
        // TODO
        serial_logger.printf(
            "syscall_get_page_address_from_object hit unimpmemented stuff, failing...\n");
        syscall_error(current_task) = -ENOSYS;
        return;
    }

    syscall_return(current_task) = page.val.get_phys_addr();
}

void syscall_cpu_for_interrupt(TaskDescriptor *current_task)
{
    auto gsi          = syscall_arg(current_task, 0, 0);
    auto flags        = syscall_flags(current_task);

    bool edge       = !(flags & 0x01);
    bool active_low = (flags & 0x02);

    auto group = current_task->rights_namespace.load(std::memory_order::consume);
    if (!group) {
        syscall_error(current_task) = -ESRCH;
        return;
    }

    // TODO: Check permissions here (superuser right or something)

    auto result = allocate_or_get_handler(gsi, edge, active_low);
    if (!result.success()) {
        syscall_error(current_task) = result.result;
        return;
    }

    auto right = IntSourceRight::create_for_group(result.val, group);
    if (!right.success()) {
        syscall_error(current_task) = right.result;
        return;
    }

    syscall_return(current_task) = right.val->right_sender_id;
}

void syscall_set_right0(TaskDescriptor *current)
{
    u64 right_id = syscall_arg64(current, 0);

    auto group = current->rights_namespace.load(std::memory_order::consume);
    if (!group) {
        syscall_error(current) = -ESRCH;
        return;
    }

    auto right = group->atomic_get_right(right_id);
    if (!right) {
        syscall_error(current) = -ESRCH;
        return;
    }

    if (right->type() != RightType::SendMany) {
        syscall_error(current) = -EPERM;
        return;
    }

    syscall_error(current) = set_right0(right, group);
}

void syscall_set_namespace(TaskDescriptor *current)
{
    u64 id        = syscall_arg64(current, 0);
    unsigned type = syscall_arg(current, 1, 1);
    switch (type) {
    case NAMESPACE_RIGHTS: {
        auto old_namespace = current->rights_namespace.load(std::memory_order::consume);
        auto group         = TaskGroup::get_task_group(id);
        if (!group) {
            syscall_error(current) = -ESRCH;
            return;
        }

        {
            Auto_Lock_Scope l(group->tasks_lock);
            if (!group->alive()) {
                syscall_error(current) = -ESRCH;
                return;
            }

            if (!group->task_in_group(current->task_id)) {
                syscall_error(current) = -ESRCH;
                return;
            }

            current->rights_namespace.store(group, std::memory_order::release);
        }

        syscall_return(current) = old_namespace ? old_namespace->get_id() : 0;
    } break;
    default:
        syscall_error(current) = -EINVAL;
    }
}

void syscall_create_right(TaskDescriptor *current)
{
    u64 port_id    = syscall_arg64(current, 0);
    ulong ptr      = syscall_arg(current, 1, 1);
    unsigned flags = syscall_flags(current);

    // serial_logger.printf("syscall_create_right port_id %li ptr %lx flags %lx\n", port_id, ptr, flags);

    auto group = current->rights_namespace.load(std::memory_order::consume);
    if (!group) {
        syscall_error(current) = -ESRCH;
        return;
    }

    auto port_result = current->get_port(port_id);
    if (!port_result.success()) {
        syscall_error(current) = port_result.result;
        return;
    }
    auto port = port_result.val;

    auto right_id = port->new_right_id();
    if (ptr) {
        auto b = copy_to_user((const char *)&right_id, (char *)ptr, sizeof(right_id));
        if (!b.success()) {
            syscall_error(current) = b.result;
            return;
        }

        if (not b.val)
            return;
    }

    ReturnStr<Right *> result;
    if (flags & CREATE_RIGHT_SEND_ONCE) {
        result = SendOnceRight::create_for_group(port, group, right_id);
    } else {
        result = SendManyRight::create_for_group(port, group, right_id);
    }
    if (!result.success()) {
        syscall_error(current) = result.result;
        return;
    }

    syscall_return(current) = result.val->right_sender_id;
}

void send_message_right(TaskDescriptor *current)
{
    u64 right_id      = syscall_arg64(current, 0);
    u64 reply_port_id = syscall_arg64(current, 1);
    auto flags        = syscall_flags(current);

    ulong args[3];
    auto result = syscall_args_checked(current, 2, 2, 3, args);
    if (!result.success()) {
        syscall_error(current) = result.result;
        return;
    }

    if (!result.val)
        panic("Blocking not implemented");

    auto [message, size, aux_data] = args;
    auto buffer                    = to_buffer_from_user((void *)message, size);
    if (!buffer.success()) {
        syscall_error(current) = result.result;
        return;
    }

    if (!buffer.val)
        panic("Blocking not implemented");

    // This can sometimes be omitted when sending message to right 0, but checking it is expensive
    // and kinda makes no sense, since userspace would probably create reply right anyway...
    auto group = current->rights_namespace.load(std::memory_order::consume);
    if (!group) {
        syscall_error(current) = -ESRCH;
        return;
    }

    Right *right;
    if (right_id) {
        right = group->atomic_get_right(right_id);
    } else {
        auto id = atomic_right0_id();
        right   = kernel_tasks->atomic_get_right(id);
    }

    if (!right) {
        syscall_error(current) = {-ENOENT, 0};
        return;
    }

    Port *reply_port = nullptr;
    if (reply_port_id) {
        auto result = current->get_port(reply_port_id);
        if (!result.success()) {
            syscall_error(current) = result.result;
            return;
        }
        reply_port = result.val;
    }

    ipc::rights_array rights = {};
    if (aux_data) {
        message_extra_t d;
        auto result = copy_from_user((char *)&d, (char *)aux_data, sizeof(d));
        if (!result.success()) {
            syscall_error(current) = result.result;
            return;
        }

        if (!result.val)
            panic("Blocking not implemented");

        for (auto i = 0; i < 4; ++i) {
            if (auto id = d.extra_rights[i]; id) {
                if (!id)
                    continue;
                auto right = group->atomic_get_right(id);
                if (!right) {
                    syscall_error(current) = {-ESRCH, i + 1};
                    return;
                }

                rights[i] = right;
            }
        }
    }

    auto new_type      = flags & REPLY_CREATE_SEND_MANY ? RightType::SendMany : RightType::SendOnce;
    bool always_delete = flags & SEND_MESSAGE_DELETE_RIGHT;

    auto send_result =
        Port::send_message_right(right, group, reply_port, rights, std::move(*buffer.val),
                                 current, new_type, always_delete);
    if (!send_result.success()) {
        syscall_error(current) = {send_result.result, send_result.val.second};
        return;
    }

    // This was a fun thing to discover... (just silently wrecked userspace)
    assert(!(reply_port and !send_result.val.second));

    syscall_return(current) = send_result.val.second;
}

void syscall_delete_send_right(TaskDescriptor *current)
{
    u64 right_id = syscall_arg64(current, 0);

    auto group = current->get_rights_namespace();
    if (!group) {
        syscall_error(current) = -ESRCH;
        return;
    }

    auto right = group->atomic_get_right(right_id);
    if (!right) {
        syscall_error(current) = -ESRCH;
        return;
    }

    auto result = right->destroy(Right::DestroyReason::DeletedBySender, group);
    if (result) {
        syscall_success(current);
    } else {
        syscall_error(current) = -ENOENT;
    }
}

void syscall_accept_rights(TaskDescriptor *current)
{
    current->set_continuation(syscall_accept_rights, nullptr);

    u64 port_id    = syscall_arg64(current, 0);
    u64 message_id = syscall_arg64(current, 1);
    ulong ptr;
    auto get_result = syscall_arg_checked(current, 2, 2, ptr);
    if (!get_result.success()) {
        syscall_error(current) = get_result.result;
        return;
    }

    if (!get_result.val)
        return;

    auto group = current->get_rights_namespace();
    if (!group) {
        syscall_error(current) = -ESRCH;
        return;
    }

    GenericMessage *msg = nullptr;
    if (!message_id) {
        auto result = current->get_port(port_id);
        if (!result.success()) {
            syscall_error(current) = result.result;
            return;
        }

        auto port = result.val;
        msg = port->atomic_get_front();
    } else {
        if (current->message_hint && current->message_hint->id == message_id && current->message_hint->get_parent_port()->portno == port_id)
            msg = current->message_hint;
        else {
            auto result = current->get_port(port_id);
            if (!result.success()) {
                syscall_error(current) = result.result;
                return;
            }

            auto port = result.val;

            msg = port->atomic_get_message(message_id);
            if (msg)
                current->message_hint = msg;
        }
    }
    if (!msg) {
        syscall_error(current) = -EAGAIN;
        return;
    }

    std::array<u64, 4> rights = {};
    auto msg_rights = msg->get_rights();
    for (int i = 0; i < 4; ++i)
        if (auto right = msg_rights[i]; right) {
            rights[i] = group->atomic_new_right_id();
        }

    auto result = copy_to_user((const char *)&rights, (char *)ptr, sizeof(rights));
    if (!result.success()) {
        syscall_error(current) = result.result;
        return;
    }

    if (!result.val)
        panic("Blocking not implemented");

    syscall_error(current) = group->transfer_rights(msg, rights);
}

void syscall_dup_right(TaskDescriptor *current)
{
    u64 right_id = syscall_arg64(current, 0);

    auto group = current->get_rights_namespace();
    if (!group) {
        syscall_error(current) = -ESRCH;
        return;
    }

    auto right = group->atomic_get_right(right_id);
    if (!right) {
        syscall_error(current) = -ENOENT;
        return;
    }

    auto result = right->duplicate(group);
    if (!result.success()) {
        syscall_error(current) = result.result;
        return;
    }

    syscall_return(current) = result.val.second;
}

void syscall_transfer_right(TaskDescriptor *current)
{
    u64 to_group = syscall_arg64(current, 0);
    u64 right_id = syscall_arg64(current, 1);
    // Also maybe flags, when the groups eventually get handles to
    // them, so that the handle can be used instead of the group...

    auto group = current->get_rights_namespace();
    if (!group) {
        syscall_error(current) = -ESRCH;
        return;
    }

    // TODO: Add permissions or whatever
    const auto group_ptr = TaskGroup::get_task_group(to_group);
    if (!group_ptr) {
        syscall_error(current) = -ENOENT;
        return;
    }

    auto right = group->atomic_get_right(right_id);
    if (!right) {
        syscall_error(current) = -ENOENT;
        return;
    }

    // This has a potentiall for a race condition, where under the right circumstances, the right might
    // be transfered to a different group, and right back, after which it will be moved by using its old
    // id, and none of the syscalls will fail. But this implies a dumb userspace, and perhaps its their mistake?
    // (need to think about this...)
    auto result = right->atomic_transfer_to_group(group, group_ptr);
    if (!result.success()) {
        syscall_error(current) = result.result;
        return;
    }

    syscall_return(current) = result.val;
}

void syscall_get_mem_object_size(TaskDescriptor *current)
{
    u64 object_id = syscall_arg64(current, 0);
    // auto flags = syscall_flags(current);

    auto res = mem_object_right(current, object_id);
    if (!res.success()) {
        syscall_error(current) = res.result;
        return;
    }

    assert(res.val);
    auto object = res.val->mem_object;

    if (!object) {
        syscall_error(current) = -ENOENT;
        return;
    }

    syscall_return(current) = object->atomic_size_bytes();
}

void syscall_get_right_type(TaskDescriptor *current)
{
    u64 right_id = syscall_arg64(current, 0);

    auto group = current->get_rights_namespace();
    if (!group) {
        syscall_error(current) = -ESRCH;
        return;
    }

    Right *right;
    if (right_id) {
        right = group->atomic_get_right(right_id);
    } else {
        auto id = atomic_right0_id();
        right   = kernel_tasks->atomic_get_right(id);
    }

    if (!right) {
        syscall_error(current) = -ENOENT;
        return;
    }

    syscall_return(current) = right->type_as_int();
}

void syscall_watch_right(TaskDescriptor *current)
{
    u64 right_id = syscall_arg64(current, 0);
    u64 port_id  = syscall_arg64(current, 1);

    auto group = current->get_rights_namespace();
    if (!group) {
        syscall_error(current) = -ESRCH;
        return;
    }

    Right *right;
    if (right_id) {
        right = group->atomic_get_right(right_id);
    } else {
        // Right 0 will probably fail, but allow this anyway for consistency
        auto id = atomic_right0_id();
        right   = kernel_tasks->atomic_get_right(id);
    }

    if (!right) {
        syscall_error(current) = -ENOENT;
        return;
    }

    auto port_result = current->get_port(port_id);
    if (!port_result.success()) {
        syscall_error(current) = port_result.result;
        return;
    }
    auto port = port_result.val;

    auto result = right->atomic_watch(port);
    if (!result.success()) {
        syscall_error(current) = result.result;
        return;
    }

    syscall_return(current) = result.val;
}

void syscall_delete_port(TaskDescriptor *current)
{
    u64 port_id = syscall_arg64(current, 0);

    auto port_result = current->get_port(port_id);
    if (!port_result.success()) {
        syscall_error(current) = port_result.result;
        return;
    }

    auto port = port_result.val;

    bool result = port->delete_self();
    if (result) {
        syscall_success(current);
        current->port_hint = nullptr;
        current->message_hint = nullptr;
    } else {
        syscall_error(current) = -ENOENT;
    }
}

void syscall_create_timer(TaskDescriptor *current)
{
    u64 port_id = syscall_arg64(current, 0);

    auto result = current->get_port(port_id);
    if (!result.success()) {
        syscall_error(current) = result.result;
        return;
    }
    auto port = result.val;

    auto timer = TimerRight::create_for_port(port);
    if (!timer.success()) {
        syscall_error(current) = timer.result;
        return;
    }

    assert(timer.val);

    syscall_return(current) = timer.val->right_parent_id;
}

void syscall_set_timer_deadline(TaskDescriptor *task)
{    
    auto flags = syscall_flags(task);
    u64 offset = 0;
    if (flags & PMOS_SET_TIMER_RELATIVE) {
        offset = get_ns_since_bootup();
    }

    u64 port_id = syscall_arg64(task, 0);
    u64 right_id = syscall_arg64(task, 1);
    u64 deadline;
    auto result = syscall_arg64_checked(task, 2, deadline);
    if (!result) {
        syscall_error(task) = result.result;
        return;
    }

    auto port_result = task->get_port(port_id);
    if (!port_result.success()) {
        syscall_error(task) = port_result.result;
        return;
    }
    auto port_ptr = port_result.val;

    auto right = port_ptr->atomic_get_right(right_id);
    if (!right) {
        syscall_error(task) = -ENOENT;
        return;
    }

    if (right->receive_type() != RightType::Timer) {
        syscall_error(task) = -EBADF;
        return;
    }
    auto timer_right = static_cast<TimerRight *>(right);

    syscall_error(task) = timer_right->set_deadline(deadline + offset);
}

void syscall_debug_log(TaskDescriptor *task)
{
    ulong ptr = syscall_arg(task, 0, 0);
    ulong size = syscall_arg(task, 1, 0);

    if (size == 0) {
        syscall_success(task);
        return;
    }

    pmos::containers::vector<char> buffer;
    if (!buffer.resize(size)) {
        syscall_error(task) = -ENOMEM;
        return;
    }

    task->set_continuation(syscall_debug_log);

    auto result = copy_from_user((char *)buffer.data(), (const char *)ptr, size);
    if (!result.success()) {
        syscall_error(task) = result.result;
        return;
    }

    if (!result.val)
        return;

    serial_logger.log(buffer.data(), size);

    syscall_success(task);
}

static void cancel_futex_wait(TaskDescriptor *task, i64 reason)
{
    auto removed = task->futex_try_remove();
    task->timer_try_remove();

    if (removed)
        syscall_error(task) = reason;
    else
        // Somebody has woken the futex up before the cancelation, so the futex wait has succeeded even though it's
        // been canceled now for whatever reason.
        syscall_success(task);
}

static void futex_wakeup(TaskDescriptor *task)
{
    assert(task);
    auto mask = __atomic_load_n(&task->wake_reason_mask, __ATOMIC_ACQUIRE);
    if (mask & TaskDescriptor::SCHED_WAKE_FUTEX) {
        task->futex_try_remove();
        task->timer_try_remove();
        syscall_success(task);
        return;
    }

    if (mask & TaskDescriptor::SCHED_WAKE_ATTENTION) {
        (void)task->timer_push();
        return;
    }

    if (mask & TaskDescriptor::SCHED_WAKE_TIMER) {
        cancel_futex_wait(task, -ETIMEDOUT);
        return;
    }

    // Futex has been blocked by memory, so retry reading the value

    u32 expected_value = syscall_arg(task, 2, 1);
    u32 user_value;

    auto result = atomic_read_from_user(&user_value, (u32 *)task->futex_addr);
    if (!result) {
        cancel_futex_wait(task, result.result);
        return;
    }

    if (!result.val)
        // Blocked again...
        return;


    if (user_value != expected_value) {
        cancel_futex_wait(task, -EAGAIN);
        return;
    }

    task->atomic_block_self(TaskDescriptor::SCHED_WAKE_FUTEX | TaskDescriptor::SCHED_WAKE_TIMER);
}

void syscall_futex_wait(TaskDescriptor *task)
{
    u64 timeout_ns = syscall_arg64(task, 0);
    ulong ptr = syscall_arg(task, 1, 1);
    u32 expected_value = syscall_arg(task, 2, 1);

    uint64_t deadline;
    if (task->continuation_func == nullptr) {
        deadline = timeout_ns == (u64)-1 ? -1 : get_ns_since_bootup() + timeout_ns;
    } else {
        deadline = task->timer_deadline;
    }

    task->set_continuation(syscall_futex_wait);
    task->timer_deadline = deadline;
    task->futex_addr = ptr;

    u32 user_value;
    auto result = atomic_read_from_user(&user_value, (u32 *)ptr);
    if (!result) {
        syscall_error(task) = result.result;
        return;
    }

    if (!result.val)
        return;

    if (user_value != expected_value) {
        syscall_error(task) = -EAGAIN;
        return;
    }

    task->set_continuation(futex_wakeup, cancel_futex_wait);

    task->futex_push();
    if (deadline != (u64)-1 && !task->timer_push())
        return;

    // Do a second take so wakeups are not missed
    result = atomic_read_from_user(&user_value, (u32 *)ptr);
    if (!result) {
        cancel_futex_wait(task, result.result);
        return;
    }
    if (!result.val)
        return;

    if (user_value != expected_value) {
        cancel_futex_wait(task, -EAGAIN);
        return;
    }

    task->atomic_block_self(TaskDescriptor::SCHED_WAKE_FUTEX | TaskDescriptor::SCHED_WAKE_TIMER);
}

void syscall_futex_wake(TaskDescriptor *task)
{
    ulong ptr = syscall_arg(task, 0, 0);
    bool all = syscall_arg(task, 1, 0);

    task->futex_wake(ptr, all);
    
    syscall_success(task);
}

void syscall_sleep(TaskDescriptor *task)
{
    auto sleep_cancel = [](TaskDescriptor *task, i64 reason) {
        task->timer_try_remove();
        auto current_time = get_ns_since_bootup();
        auto remaining_time = current_time > task->timer_deadline ? 0 : task->timer_deadline - current_time;
        syscall_error(task) = {reason, remaining_time};
    };
    auto sleep_wakeup = [](TaskDescriptor *task) {
        task->timer_try_remove();
        syscall_success(task);
    };

    if (!task->continuation_func) {
        auto timeout_ns = syscall_arg64(task, 0);
        if (timeout_ns == 0) {
            syscall_success(task);
            return;
        }

        auto deadline = get_ns_since_bootup() + timeout_ns;
        task->set_continuation(syscall_sleep, sleep_cancel);
        task->timer_deadline = deadline;
    }

    if (!task->timer_push())
        return;

    task->continuation_func = sleep_wakeup;

    task->atomic_block_self(TaskDescriptor::SCHED_WAKE_TIMER);
}

void syscall_delete_receive_right(TaskDescriptor *task)
{
    u64 port_id = syscall_arg64(task, 0);
    u64 right_id = syscall_arg64(task, 1);
    unsigned flags = syscall_flags(task);

    bool delete_messages = flags & DELETE_RIGHT_CLEAR_MESSAGE_QUEUE;

    auto port_result = task->get_port(port_id);
    if (!port_result.success()) {
        syscall_error(task) = port_result.result;
        return;
    }
    auto port_ptr = port_result.val;

    auto right = port_ptr->atomic_get_right(right_id);

    bool deleted_right = false;
    if (right) {
        deleted_right = right->destroy_receive_right();
    }

    size_t poped_messages = 0;

    if (delete_messages) {
        poped_messages = port_ptr->atomic_delete_messages(right_id);
    }

    if (deleted_right || poped_messages > 0) {
        syscall_return(task) = poped_messages;
        if (poped_messages > 0)
            task->message_hint = nullptr;
    } else {
        syscall_error(task) = -ENOMSG;
    }
}

void syscall_restrict_right(TaskDescriptor *task)
{
    u64 right_id = syscall_arg64(task, 0);
    unsigned mask = syscall_arg(task, 1, 1);

    auto group = task->get_rights_namespace();
    if (!group) {
        syscall_error(task) = -ESRCH;
        return;
    }

    auto right = group->atomic_get_right(right_id);
    if (!right) {
        syscall_error(task) = -ENOENT;
        return;
    }

    syscall_return(task) = right->atomic_set_permissions_mask(mask);
}

void syscall_set_tcb(TaskDescriptor *task)
{
    ulong tcb_address = syscall_arg(task, 0, 0);

    task->regs.thread_pointer() = tcb_address;

    #if defined(__x86_64__) || defined(__i386__)
    restore_segments(task);
    #endif

    syscall_success(task);
}

void syscall_get_tcb(TaskDescriptor *task)
{
    #if defined(__x86_64__) || defined(__i386__)
    save_segments(task);
    #endif

    syscall_return(task) = task->regs.thread_pointer();
}

void syscall_clone(TaskDescriptor *task)
{
    u64 task_id = syscall_arg64(task, 0);

    TaskDescriptor *dest = get_task(task_id);
    if (!dest) {
        syscall_error(task) = -ESRCH;
        return;
    }

    auto new_page_table = task->page_table->create_clone();
    if (!new_page_table) {
        syscall_error(task) = -ENOMEM;
        return;
    }

    Auto_Lock_Scope lock(dest->sched_lock);

    auto result = dest->register_page_table(new_page_table);
    if (result) {
        syscall_error(task) = result;
        return;
    }

    result = dest->inherit_registers_from_current();
    if (result) {
        syscall_error(task) = result;
        return;
    }

    syscall_return(task) = 1;
    syscall_return(dest) = 0;

    dest->init();
}

void syscall_process_for_task(TaskDescriptor *task)
{
    u64 task_id = syscall_arg64(task, 0);

    auto group = task->rights_namespace.load(std::memory_order::consume);
    if (!group) {
        syscall_error(task) = -ESRCH;
        return;
    }

    TaskDescriptor *dest;
    if (task_id == 0) {
        dest = task;
    } else {
        dest = get_task(task_id);
        if (!dest) {
            syscall_error(task) = -ESRCH;
            return;
        }
    }

    auto right = ProcessRight::create_for_group(dest->process, group);
    if (!right.success()) {
        syscall_error(task) = right.result;
        return;
    }

    syscall_return(task) = right.val->right_sender_id;
}

ReturnStr<std::pair<Process *, u32 /* mask */>> get_process_by_right(TaskDescriptor *current, u64 right_id)
{
    assert(current);
    if (right_id == 0) {
        assert(current->process);
        return std::pair<Process *, u32>(current->process, (u32)-1);
    }

    auto group = current->get_rights_namespace();
    if (!group) {
        return Error(-ESRCH);
    }

    auto right = group->atomic_get_right(right_id);
    if (!right) {
        return Error(-ENOENT);
    }

    if (right->type() != RightType::Process) {
        return Error(-EINVAL);
    }

    auto process_right = static_cast<ProcessRight *>(right);
    Auto_Lock_Scope lock(process_right->lock);
    if (!process_right->alive)
        return Error(-ENOENT);

    assert(process_right->process);
    return std::pair{process_right->process, process_right->permissions_mask};
}

void syscall_get_process_id(TaskDescriptor *task)
{
    u64 right = syscall_arg64(task, 0);

    auto result = get_process_by_right(task, right);
    if (!result.success()) {
        syscall_error(task) = result.result;
        return;
    }

    auto [process, _] = result.val;
    if (!process->atomic_alive()) {
        syscall_error(task) = -ESRCH;
        return;
    }

    syscall_return(task) = process->get_id();
}

void syscall_right_for_task_group(TaskDescriptor *task)
{
    u64 group_id = syscall_arg64(task, 0);

    auto group = task->rights_namespace.load(std::memory_order::consume);
    if (!group) {
        syscall_error(task) = -ESRCH;
        return;
    }

    TaskGroup *dest;
    if (group_id == 0) {
        dest = group;
    } else {
        dest = TaskGroup::get_task_group(group_id);
        if (!dest) {
            syscall_error(task) = -ESRCH;
            return;
        }
    }

    auto right = TaskGroupRight::create_for_group(dest, group);
    if (!right.success()) {
        syscall_error(task) = right.result;
        return;
    }

    syscall_return(task) = right.val->right_sender_id;
}

void syscall_terminate_process(TaskDescriptor *task)
{
    u64 right = syscall_arg64(task, 0);
    u32 return_value = syscall_arg(task, 1, 0);

    // TODO!!!
    (void)return_value;

    auto result = get_process_by_right(task, right);
    if (!result.success()) {
        syscall_error(task) = result.result;
        return;
    }

    auto [process, mask] = result.val;
    // if (!(mask & ProcessRight::PERM_TERMINATE)) {
    //     syscall_error(task) = -EPERM;
    //     return;
    // }

    syscall_error(task) = process->atomic_terminate(return_value);
}

void syscall_get_platform_resource(TaskDescriptor *task)
{
    auto right_id = syscall_arg64(task, 0);
    auto type = syscall_arg(task, 1, 1);
    auto index = syscall_arg(task, 2, 1);
    
    ulong args[2];
    auto result = syscall_args_checked(task, 3, 1, 2, args);
    if (!result.success()) {
        syscall_error(task) = result.result;
        return;
    }
    if (!result.val)
        return;

    auto [ptr, size] = args;

    serial_logger.printf("syscall_get_platform_resource right_id %li type %li index %li ptr %lx size %lx\n", right_id, type, index, ptr, size);
    auto group = task->get_rights_namespace();
    if (!group) {
        syscall_error(task) = -ESRCH;
        return;
    }

    auto right = group->atomic_get_right(right_id);
    if (!right) {
        syscall_error(task) = -ESRCH;
        return;
    }

    if (!right->atomic_alive()) {
        syscall_error(task) = -ENOENT;
        return;
    }

    if (right->type() != RightType::Platform) {
        syscall_error(task) = -EPERM;
        return;
    }

    switch (type) {
    #if defined(ENABLE_ACPI)
    case PLATFORM_TYPE_ACPI: {
        if (index != PLATFORM_INDEX_DESCRIPTION) {
            syscall_error(task) = -ENOSYS;
            return;
        }

        if (rsdp == RSDP_INITIALIZER) {
            syscall_error(task) = -ENOENT;
            return;
        }

        pmos_platform_acpi r = {
            .rsdp = rsdp,
        };

        auto rsize = std::min(sizeof(r), size);
        auto result = copy_to_user((const char *)&r, (char *)ptr, rsize);
        if (!result.success()) {
            syscall_error(task) = result.result;
            return;
        }
        if (!result.val)
            return;
        
        syscall_return(task) = size;
    }
        break;
    #endif // defined(ENABLE_ACPI)
    default:
        (void)index;
        (void)ptr;
        (void)size;
        syscall_error(task) = -ENOSYS;
        return;
    }
}

unsigned syscall_number(TaskDescriptor *task) { return call_flags(task) & 0xFF; }

ulong syscall_flags(TaskDescriptor *task) { return call_flags(task) >> 8; }

ulong syscall_flags_reg(TaskDescriptor *task) { return call_flags(task); }

u64 SyscallRetval::operator=(u64 value)
{
    task->continuation_func = nullptr;

    syscall_ret_low(task, 0); // SUCCESS
    syscall_ret_high(task, value);
    return value;
}

i64 SyscallError::operator=(i64 value)
{
    task->continuation_func = nullptr;

    assert(value <= 0);
    syscall_ret_low(task, value);
    return value;
}

std::pair<i64, u64> SyscallError::operator=(std::pair<i64, u64> error_value)
{
    task->continuation_func = nullptr;

    auto [error, value] = error_value;
    syscall_ret_low(task, error);
    syscall_ret_high(task, value);
    return error_value;
}

SyscallError::operator int() const { return syscall_ret_low(task); }

void syscall_success(TaskDescriptor *task) {
    task->continuation_func = nullptr;
    syscall_ret_low(task, 0);
}

ReturnStr<bool> syscall_arg_checked(TaskDescriptor *task, int arg, int args64before, ulong &value)
{
    return syscall_args_checked(task, arg, args64before, 1, &value);
}

} // namespace kernel::proc::syscalls
