#pragma once
#include <pmos/device_handler.hh>
#include <pmos/async/coroutines.hh>
#include <pmos/endian.hh>
#include <vector>
#include <pmos/containers/intrusive_list.hh>
#include <pmos/containers/intrusive_bst.hh>

namespace pmos {

struct virtq_desc {
    /* Address (guest-physical). */
    le64 addr;
    /* Length. */
    le32 len;
    /* This marks a buffer as continuing via the next field. */
    #define VIRTQ_DESC_F_NEXT 1
    /* This marks a buffer as device write-only (otherwise device read-only). */
    #define VIRTQ_DESC_F_WRITE 2
    /* This means the buffer contains a list of buffer descriptors. */
    #define VIRTQ_DESC_F_INDIRECT 4
    /* The flags as indicated above. */
    le16 flags;
    /* Next field if flags & NEXT */
    le16 next;
};
static_assert(sizeof(virtq_desc) == 16);

pmos::async::task<bool> virtio_init(pmos::DeviceHandler *handler, pmos::PortDispatcher *dispatcher);

uint32_t device_features(uint32_t index);
void driver_set_features(uint32_t index, uint32_t value);
uint32_t driver_get_features(uint32_t index);

bool negotiate_features();
bool finish_init();

struct Accessor {
    virtual uint8_t read8(unsigned offset_bytes) = 0;
    virtual uint16_t read16(unsigned offset_bytes) = 0;
    virtual uint32_t read32(unsigned offset_bytes) = 0;

    virtual void write8(unsigned offset_bytes, uint8_t value) = 0;
    virtual void write16(unsigned offset_bytes, uint16_t value) = 0;
    virtual void write32(unsigned offset_bytes, uint32_t value) = 0;
    virtual ~Accessor() = default;
};

Accessor *device_cfg();
uint8_t config_generation();

class Virtqueue {
private:
    static constexpr uint16_t DEFAULT_QUEUE_SIZE = 65536 / sizeof(virtq_desc);
    Virtqueue() = default;

    uint16_t id = 0;
    size_t notify_offset = 0;
    uint16_t size = 0;
    void *descr_table = nullptr;
    void *available_ring = nullptr;

    uint16_t last_seen_used = 0;
    void *used_ring = nullptr;

    std::vector<uint16_t> free_descs;

    pmos::async::task<uint32_t> run_chain(uint16_t head);

    pmos::async::task<std::vector<uint16_t>> allocate_descriptors(size_t count);
    void return_descriptors(std::vector<uint16_t> descs);

    struct WaitDescriptors {
        inline bool await_ready() noexcept
        {
            return false;
        }
        inline void await_suspend(std::coroutine_handle<> h)
        {
            this->h = h;
            queue.waiters.push_back(this);
        }
        inline void await_resume() noexcept
        {}

        std::coroutine_handle<> h;
        Virtqueue &queue;
        pmos::containers::DoubleListHead<WaitDescriptors> node;
        uint16_t count;

        WaitDescriptors(Virtqueue &queue, uint16_t count): queue(queue), count(count)
        {}
    };

    pmos::containers::CircularDoubleList<WaitDescriptors, &WaitDescriptors::node> waiters;

    struct AvailDescriptor {
        inline bool await_ready() noexcept
        {
            return false;
        }
        inline void await_suspend(std::coroutine_handle<> h)
        {
            this->h = h;
            queue.avail_waiters.insert(this);
        }
        inline uint32_t await_resume() noexcept
        {
            return size;
        }

        std::coroutine_handle<> h;
        Virtqueue &queue;
        uint16_t index;
        pmos::containers::RBTreeNode<AvailDescriptor> node;
        uint32_t size;

        AvailDescriptor(Virtqueue &queue, uint16_t index): queue(queue), index(index)
        {}
    };

    pmos::containers::RedBlackTree<AvailDescriptor, &AvailDescriptor::node,
                                   detail::TreeCmp<AvailDescriptor, uint16_t, &AvailDescriptor::index>>::RBTreeHead
        avail_waiters;

    void ring();

public:
    void poll();

    static Virtqueue *create(uint16_t size = DEFAULT_QUEUE_SIZE);

    pmos::async::task<uint32_t> execute_chain(std::span<virtq_desc> descriptors);
};

} // namespace pmos
