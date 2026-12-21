#pragma once

#include <memory/rcu.hh>
#include <pmos/containers/intrusive_bst.hh>
#include <pmos/containers/intrusive_list.hh>
#include <types.hh>
#include <lib/memory.hh>
#include "messaging.hh"
#include <pmos/system.h>

namespace kernel::proc
{
class TaskGroup;
}

namespace kernel::paging
{
    class Mem_Object;
}

namespace kernel::ipc
{

struct Message;
class Port;

enum class RightType : u8 {
    SendOnce,
    SendMany,
    MemObject,
    InterruptSource,
    InterruptNotification,
    Timer,
    Process,
    TaskGroup,
    Platform,
};

struct Right {
    union {
        Message *parent_message = nullptr;
        proc::TaskGroup *parent_group;
    };

    pmos::containers::RBTreeNode<Right> task_group_head;

    // TODO: right_sender_id is a bad name...

    /// Sender-facing id (gets changed when the right is copied/moved, depending on the task group)
    u64 right_sender_id = 0;

    // Permissions bitmask for different types of rights
    u32 permissions_mask = 0;

    u32 atomic_get_permissions_mask() const;
    u32 atomic_set_permissions_mask(u32 mask_to_and);

    bool alive : 1      = true;
    bool of_message : 1 = false;
    bool right_0 : 1    = false;
    // Define this bit here to save space
    bool sent : 1              = false;
    bool notification_port : 1 = false;

    mutable Spinlock lock;

    enum class DestroyReason {
        DeletedBySender,
        DeletedByReceiver,
        SendingMessage,
    };

    bool destroy(DestroyReason reason, proc::TaskGroup *match_group = nullptr);
    virtual bool destroy_nolock(DestroyReason reason, proc::TaskGroup *match_group = nullptr);

    // Here, the reason would be DeletedBySender
    void destroy_deleting_message();

    virtual void rcu_push() = 0;

    bool of_group(proc::TaskGroup *) const;
    bool atomic_alive() const;

    ReturnStr<u64> atomic_transfer_to_group(proc::TaskGroup *from, proc::TaskGroup *to);
    // Atomically creates and returns right and its id in sender
    virtual ReturnStr<std::pair<Right *, u64>> duplicate(proc::TaskGroup *) = 0;

    virtual RightType type() const = 0;
    virtual ~Right() = default;
    virtual void remove_from_parent() = 0;

    unsigned type_as_int() const;

    // Don't take task group here, since it doesn't matter if userspace tries to race this, and gets
    // to run this after the right had been sent.
    virtual ReturnStr<u64> atomic_watch(Port *port);
};

struct ReceiveRight: GenericMessage {
    union {
        pmos::containers::RBTreeNode<ReceiveRight> parent_head = {};
        memory::RCU_Head rcu_head;
    };

    // Parent port
    Port *parent = nullptr;

    /// Parent-facing id (does not change, and gets copied when right is duplicated)
    u64 right_parent_id = 0;

    virtual bool destroy_receive_right() = 0;
    virtual ~ReceiveRight() = default;

    virtual RightType receive_type() const = 0;

    // GenericMessage overrides
    virtual size_t size() const override;
    virtual ReturnStr<bool> copy_to_user_buff(char *buff, size_t max_size) const override;
    virtual u64 sent_with_right() const override;
    virtual u64 sender_task_id() const override;
    virtual u64 sender_process_id() const override;
};

struct SendRight: Right, ReceiveRight {
    // TODO(-ish): This shouldn't be a receive right
    virtual u64 right_id_in_receiver() const;

    virtual void rcu_push() override;
    virtual void remove_from_parent() override;

    // ReceiveRight override
    virtual bool destroy_receive_right() override;

    virtual Port *parent_port() = 0;
};

struct SendManyRightShared;

struct SendManyRight final: SendRight {
    virtual u64 right_id_in_receiver() const override;

    // This stuff is racey, and allows to potentially leak the right IDs in the namespace of the receiver,
    // if this right gets sent, before the ID has been returned to userspace, which seems like a very small issue, but is it?
    static ReturnStr<SendManyRight *> create_for_group(Port *port, proc::TaskGroup *group, u64 id_in_parent);

    virtual ReturnStr<std::pair<Right *, u64>> duplicate(proc::TaskGroup *) override;
    virtual RightType type() const override;
    virtual RightType receive_type() const override;

    virtual bool destroy_nolock(DestroyReason reason, proc::TaskGroup *match_group = nullptr) override;

    pmos::containers::DoubleListHead<SendManyRight> send_many_node;
    SendManyRightShared *shared = nullptr;

    // GenericMessage overrides
    virtual void delete_self() override;

    virtual Port *parent_port() override;

    static std::pair<klib::unique_ptr<SendRight>, klib::unique_ptr<ReceiveRight>> create_for_message();

    // Don't take task group here, since it doesn't matter if userspace tries to race this, and gets
    // to run this after the right had been sent.
    ReturnStr<u64> atomic_watch(Port *port) override;

    // GenericMessage overrides
    virtual size_t size() const override;
    virtual ReturnStr<bool> copy_to_user_buff(char *buff, size_t max_size) const override;
};

struct SendOnceRight final: SendRight {
    static ReturnStr<SendOnceRight *> create_for_group(Port *port, proc::TaskGroup *group, u64 id_in_parent);

    virtual ReturnStr<std::pair<Right *, u64>> duplicate(proc::TaskGroup *) override;
    virtual RightType type() const override;
    virtual RightType receive_type() const override;

    // Right overrides
    virtual bool destroy_nolock(DestroyReason reason, proc::TaskGroup *match_group = nullptr) override;
    virtual void delete_self() override;

    virtual Port *parent_port() override;

    static klib::unique_ptr<SendOnceRight> create_for_message();
};

struct SendManyRightShared final: ReceiveRight {
    Spinlock lock;
    bool alive: 1 = true;
    using list = pmos::containers::CircularDoubleList<SendManyRight, &SendManyRight::send_many_node>;
    list send_many_rights;

    void rcu_push();

    virtual bool destroy_receive_right() override;
    virtual RightType receive_type() const override;

    // GenericMessage overrides
    virtual void delete_self() override;
};

struct MemObjectRight final: Right {
    union {
        pmos::containers::DoubleListHead<MemObjectRight> parent_node = {};
        memory::RCU_Head rcu_head;
    };

    klib::shared_ptr<paging::Mem_Object> mem_object;

    static constexpr u32 PERM_ALL = RIGHT_PERMISSION_READ | RIGHT_PERMISSION_WRITE | RIGHT_PERMISSION_EXECUTE | RIGHT_PERMISSION_MANAGE;

    virtual ReturnStr<std::pair<Right *, u64>> duplicate(proc::TaskGroup *) override;

    virtual RightType type() const override;
    virtual void rcu_push() override;
    virtual void remove_from_parent() override;

    static ReturnStr<MemObjectRight *> create_for_group(klib::shared_ptr<paging::Mem_Object> mem_object,
                                            proc::TaskGroup *group, u32 permissions = PERM_ALL);
};

// Returns nullptr if the right is not a send right
SendRight *to_send_right(Right *r);

SendManyRight *to_send_many_right(Right *r);

u64 atomic_right0_id();
kresult_t set_right0(Right *right, proc::TaskGroup *right_parent);

} // namespace kernel::ipc
