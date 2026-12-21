#pragma once

#include <messaging/rights.hh>

namespace kernel::platform
{

struct PlatformRight final: ipc::Right {
    static ReturnStr<PlatformRight *> create_for_group(proc::TaskGroup *group);

    virtual void rcu_push() override;

    virtual ReturnStr<std::pair<ipc::Right *, u64>> duplicate(proc::TaskGroup *) override;
    virtual ipc::RightType type() const override;
    virtual void remove_from_parent() override;

    memory::RCU_Head rcu_head;
};

} // namespace kernel::platform
