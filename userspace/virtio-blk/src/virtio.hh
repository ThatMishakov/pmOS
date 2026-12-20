#pragma once
#include <pmos/device_handler.hh>
#include <pmos/async/coroutines.hh>
#include <pmos/endian.hh>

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

    size_t notify_offset = 0;
    uint16_t size = 0;
    void *descr_table = nullptr;
    void *available_ring = nullptr;
    void *used_ring = nullptr;
public:
    static Virtqueue *create(uint16_t size = DEFAULT_QUEUE_SIZE);

    pmos::async::task<size_t> execute_chain(std::span<virtq_desc> descriptors);
};

} // namespace pmos
