#include "platform.hh"
#include <errno.h>
#include <processes/task_group.hh>
#include <sched/sched.hh>

using namespace kernel;
using namespace kernel::platform;

ReturnStr<PlatformRight *> PlatformRight::create_for_group(proc::TaskGroup *group)
{
    assert(group);

    klib::unique_ptr<PlatformRight> new_right = new PlatformRight();
    if (!new_right)
        return Error(-ENOMEM);

    Auto_Lock_Scope l(group->rights_lock);
    if (!group->atomic_alive())
        return Error(-ESRCH);

    new_right->parent_group = group;
    new_right->right_sender_id = ++group->current_right_id;
    group->rights.insert(new_right.get());
    return Success(new_right.release());
}

void PlatformRight::rcu_push()
{
    rcu_head.rcu_func = [](void *self, bool) {
        PlatformRight *t =
            reinterpret_cast<PlatformRight *>(reinterpret_cast<char *>(self) - offsetof(PlatformRight, rcu_head));
        delete t;
    };
    sched::get_cpu_struct()->heap_rcu_cpu.push(&rcu_head);
}

ReturnStr<std::pair<ipc::Right *, u64>> PlatformRight::duplicate(proc::TaskGroup *group)
{
    klib::unique_ptr<PlatformRight> new_right = new PlatformRight();
    if (!new_right)
        return Error(-ENOMEM);

    new_right->parent_group = group;
    new_right->permissions_mask = permissions_mask;
    Auto_Lock_Scope l(group->rights_lock);
    if (!group->atomic_alive())
        return Error(-ESRCH);

    new_right->right_sender_id = ++group->current_right_id;
    group->rights.insert(new_right.get());
    auto ptr = new_right.release();
    return Success(std::make_pair(ptr, ptr->right_sender_id));
}

ipc::RightType PlatformRight::type() const
{
    return ipc::RightType::Platform;
}

void PlatformRight::remove_from_parent()
{}
