#include "virtio.hh"
#include <iostream>
#include <pmos/io.h>
#include <cassert>
#include <pmos/memory.h>
#include <sys/mman.h>
#include <pmos/endian.hh>
#include <pmos/utility/scope_guard.hh>
#include <vector>
#include <pmos/ipc.h>

using namespace pmos;

constexpr uint8_t VIRTIO_PCI_CAP_COMMON_CFG = 1;
constexpr uint8_t VIRTIO_PCI_CAP_NOTIFY_CFG = 2;
constexpr uint8_t VIRTIO_PCI_CAP_ISR_CFG    = 3;
constexpr uint8_t VIRTIO_PCI_CAP_DEVICE_CFG = 4;
constexpr uint8_t VIRTIO_PCI_CAP_PCI_CFG    = 5;

constexpr uint8_t ACKNOWLEDGE = 1;
constexpr uint8_t DRIVER      = 2;
constexpr uint8_t DRIVER_OK   = 4;
constexpr uint8_t FEATURES_OK = 8;
constexpr uint8_t DEVICE_NEEDS_RESET = 64;
constexpr uint8_t FAILED      = 128;

struct virtio_pci_common_cfg {
    /* About the whole device. */
    le32 device_feature_select; /* read-write */
    le32 device_feature; /* read-only for driver */
    le32 driver_feature_select; /* read-write */
    le32 driver_feature; /* read-write */
    le16 msix_config; /* read-write */
    le16 num_queues; /* read-only for driver */
    u8 device_status; /* read-write */
    u8 config_generation; /* read-only for driver */

    /* About a specific virtqueue. */
    le16 queue_select; /* read-write */
    le16 queue_size; /* read-write */
    le16 queue_msix_vector; /* read-write */
    le16 queue_enable; /* read-write */
    le16 queue_notify_off; /* read-only for driver */
    le64 queue_desc; /* read-write */
    le64 queue_driver; /* read-write */
    le64 queue_device; /* read-write */
};

namespace {

void *virtio_mmio = nullptr;

struct MMIOAccessor: public Accessor {
    MMIOAccessor() = default;

    void *virt_addr {};
    MMIOAccessor(void *addr): virt_addr(addr) {}
    uint8_t read8(unsigned offset) override {
        return mmio_readb(reinterpret_cast<uint8_t *>(virt_addr) + offset);
    }
    uint16_t read16(unsigned offset) override {
        return mmio_readh(reinterpret_cast<uint16_t *>(virt_addr) + offset/2);
    }
    uint32_t read32(unsigned offset) override {
        return mmio_readl(reinterpret_cast<uint32_t *>(virt_addr) + offset/4);
    }
    void write8(unsigned offset, uint8_t value) override {
        mmio_writeb(reinterpret_cast<uint8_t *>(virt_addr) + offset, value);
    }
    void write16(unsigned offset, uint16_t value) override {
        mmio_writeh(reinterpret_cast<uint16_t *>(virt_addr) + offset/2, value);
    }
    void write32(unsigned offset, uint32_t value) override {
        mmio_writel(reinterpret_cast<uint32_t *>(virt_addr) + offset/4, value);
    }
};

std::vector<Virtqueue *> virtqueues;

std::pair<uint32_t, uint32_t> split_le(uint64_t value)
{
    return {convert_le(static_cast<uint32_t>(value & 0xffffffff)),
            convert_le(static_cast<uint32_t>(value >> 32))};
}

pmos::DeviceHandler *virtio_controller = nullptr;
pmos::PortDispatcher *dispatcher = nullptr;

struct PCIBar {
    void *virt_addr;
    uint64_t size;
};

std::array<std::optional<PCIBar>, 6> pci_bars = {};

// TODO: Handle IO ports...
pmos::async::task<std::unique_ptr<Accessor>> get_pci_capability(uint8_t bar, unsigned offset, size_t size)
{
    if (bar >= pci_bars.size()) {
        std::cout << "virtio: Invalid BAR index for capability: " << (int)bar << std::endl;
        co_return nullptr;
    }

    auto &pci_bar = pci_bars[bar];
    if (!pci_bar) {
        try {
            auto resource = co_await virtio_controller->get_resource(pmos::DeviceHandler::PCIBar{}, bar);
            switch (resource.type) {
            case pmos::DeviceHandler::ResourceType::Memory: {
                auto mem_req = create_phys_map_region(0, nullptr, resource.size, PROT_READ | PROT_WRITE, resource.base);
                if (mem_req.result != SUCCESS) {
                    std::cout << "virtio: Failed to map PCI BAR " << (int)bar << " at physical address 0x" << std::hex << resource.base << std::dec << std::endl;
                    co_return nullptr;
                }

                pci_bar = PCIBar{
                    .virt_addr = mem_req.virt_addr,
                    .size      = resource.size,
                };
            }
                break;
            case pmos::DeviceHandler::ResourceType::IO:
                std::cout << "virtio: BAR " << (int)bar << " is an IO port, which is not supported yet!" << std::endl;
                co_return nullptr;
            default:
                std::cout << "virtio: BAR " << (int)bar << " is of unknown type!" << std::endl;
                co_return nullptr;
            }
        } catch (const std::system_error &e) {
            std::cout << "virtio: Failed to get PCI BAR " << (int)bar << ": " << e.what() << std::endl;
            co_return nullptr;
        }
    }

    assert(pci_bar);
    assert(pci_bar->virt_addr);
    assert(pci_bar->size > 0);

    if (offset + size > pci_bar->size) {
        std::cout << "virtio: Capability at BAR " << (int)bar << " offset " << offset << " size " << size << " exceeds BAR size " << pci_bar->size << std::endl;
        co_return nullptr;
    }

    struct PCIBarAccessor : public Accessor {
        void *virt_addr;
        PCIBarAccessor(void *addr) : virt_addr(addr) {}
        uint8_t read8(unsigned offset) override {
            return mmio_readb(reinterpret_cast<uint8_t *>(virt_addr) + offset);
        }
        uint16_t read16(unsigned offset) override {
            return mmio_readh(reinterpret_cast<uint16_t *>(virt_addr) + offset/2);
        }
        uint32_t read32(unsigned offset) override {
            return mmio_readl(reinterpret_cast<uint32_t *>(virt_addr) + offset/4);
        }
        void write8(unsigned offset, uint8_t value) override {
            mmio_writeb(reinterpret_cast<uint8_t *>(virt_addr) + offset, value);
        }
        void write16(unsigned offset, uint16_t value) override {
            mmio_writeh(reinterpret_cast<uint16_t *>(virt_addr) + offset/2, value);
        }
        void write32(unsigned offset, uint32_t value) override {
            mmio_writel(reinterpret_cast<uint32_t *>(virt_addr) + offset/4, value);
        }
    };

    co_return std::make_unique<PCIBarAccessor>(static_cast<void *>(static_cast<char *>(pci_bar->virt_addr) + offset));
}

pmos::async::task<std::unique_ptr<Accessor>> parse_capability(uint16_t offset)
{
    auto bar = co_await virtio_controller->pci_readb(offset + 4);

    auto off = co_await virtio_controller->pci_readl(offset + 8);
    auto length = co_await virtio_controller->pci_readl(offset + 12);
    co_return co_await get_pci_capability(bar, off, length);
}

std::unique_ptr<Accessor> virtio_common;
std::unique_ptr<Accessor> virtio_notify;
size_t notify_multiplier = 0;

std::unique_ptr<Accessor> virtio_isr;
std::unique_ptr<Accessor> virtio_device_cfg;

pmos::async::task<bool> init_pci()
{
    std::cout << "virtio: Initializing PCI virtio controller..." << std::endl;

    unsigned idx = 0;
    while (auto cap = co_await virtio_controller->pci_get_capability(0x09, idx++)) {
        auto cfg_type = co_await virtio_controller->pci_readb(cap + 3);
        switch (cfg_type) {
        case VIRTIO_PCI_CAP_COMMON_CFG: {
            if (virtio_common)
                continue;
            virtio_common = co_await parse_capability(cap);
            break;
        }
        case VIRTIO_PCI_CAP_NOTIFY_CFG: {
            if (virtio_notify)
                continue;
            virtio_notify = co_await parse_capability(cap);

            notify_multiplier = co_await virtio_controller->pci_readl(cap + 16);
            break;
        }
        case VIRTIO_PCI_CAP_ISR_CFG: {
            if (virtio_isr)
                continue;
            virtio_isr = co_await parse_capability(cap);
            break;
        }
        case VIRTIO_PCI_CAP_DEVICE_CFG: {
            if (virtio_device_cfg)
                continue;
            virtio_device_cfg = co_await parse_capability(cap);
            break;
        }
        case VIRTIO_PCI_CAP_PCI_CFG: {
            break;
        }
        default:
            break;
        }
    }

    if (!virtio_common || !virtio_notify || !virtio_isr) {
        std::cout << "virtio: Failed to find all required virtio capabilities!" << std::endl;
        co_return false;
    }

    // Reset the device
    virtio_common->write8(0x14, 0);

    // ACKNOWLEDGE
    virtio_common->write8(0x14, ACKNOWLEDGE);

    // DRIVER
    virtio_common->write8(0x14, ACKNOWLEDGE | DRIVER);

    co_return true;
}

pmos::async::task<bool> init_virtio_mmio()
{
    std::cout << "virtio: Initializing MMIO virtio controller..." << std::endl;

    auto resource = co_await virtio_controller->get_resource(pmos::DeviceHandler::GenericResource{}, 0, {}, pmos::DeviceHandler::ResourceType::Memory);
    if (resource.type != pmos::DeviceHandler::ResourceType::Memory) {
        std::cout << "virtio: Failed to get MMIO resource for virtio device!" << std::endl;
        co_return false;
    }

    const uint64_t page_size = getpagesize();
    const auto addr_aligned = resource.base & ~(page_size - 1);
    constexpr size_t virtio_mmio_size = 0x200; // 512 bytes
    const auto size_aligned = (virtio_mmio_size + page_size - 1) & ~(page_size - 1);

    auto mem_req = create_phys_map_region(0, nullptr, size_aligned, PROT_READ | PROT_WRITE, addr_aligned);
    if (mem_req.result != SUCCESS) {
        std::cout << "virtio: Failed to map MMIO region for virtio device!" << std::endl;
        co_return false;
    }

    virtio_mmio = static_cast<uint32_t *>(mem_req.virt_addr);

    auto magic = mmio_readl(static_cast<uint32_t *>(virtio_mmio) + 0x00 / 4);
    if (convert_le(magic) != 0x74726976) {
        std::cout << "virtio: Invalid magic value for MMIO virtio device!" << std::endl;
        co_return false;
    }

    // Reset the device
    mmio_writeb(static_cast<uint8_t *>(virtio_mmio) + 0x14, 0);

    // ACKNOWLEDGE
    mmio_writeb(static_cast<uint8_t *>(virtio_mmio) + 0x14, ACKNOWLEDGE);

    // DRIVER
    mmio_writeb(static_cast<uint8_t *>(virtio_mmio) + 0x14, ACKNOWLEDGE | DRIVER);

    co_return true;
}

uint32_t pci_get_features(uint32_t index)
{
    virtio_common->write32(0x00, convert_le(index));
    return convert_le(virtio_common->read32(0x04));
}

void pci_set_driver_features(uint32_t index, uint32_t value)
{
    virtio_common->write32(0x08, convert_le(index));
    virtio_common->write32(0x0c, convert_le(value));
}

uint32_t pci_driver_get_features(uint32_t index)
{
    virtio_common->write32(0x08, convert_le(index));
    return convert_le(virtio_common->read32(0x0c));
}

uint8_t pci_config_generation()
{
    return virtio_common->read8(0x15);
}

uint16_t pci_num_virtqueues()
{
    return convert_le(virtio_common->read16(0x12));
}
void pci_queue_select(uint16_t index)
{
    virtio_common->write16(0x16, convert_le(index));
}
uint16_t pci_queue_size()
{
    return convert_le(virtio_common->read16(0x18));
}
void pci_queue_set_desc(uint64_t addr)
{
    auto [low, high] = split_le(addr);
    virtio_common->write32(0x20, low);
    virtio_common->write32(0x24, high);
}
void pci_queue_set_driver(uint64_t addr)
{
    auto [low, high] = split_le(addr);
    virtio_common->write32(0x28, low);
    virtio_common->write32(0x2c, high);
}
void pci_queue_set_device(uint64_t addr)
{
    auto [low, high] = split_le(addr);
    virtio_common->write32(0x30, low);
    virtio_common->write32(0x34, high);
}
void pci_queue_set_size(uint16_t size)
{
    virtio_common->write16(0x18, convert_le(size));
}
uint16_t pci_queue_notify_offset()
{
    return convert_le(virtio_common->read16(0x1e));
}
void pci_notify_queue(uint16_t notify_off, uint16_t queue_index)
{
    virtio_notify->write16(notify_off * notify_multiplier, convert_le(queue_index));
}
void pci_queue_set_enable(uint16_t enable)
{
    virtio_common->write16(0x1c, convert_le(enable));
}

uint32_t mmio_get_features(uint32_t index)
{
    assert(virtio_mmio);
    mmio_writel(static_cast<uint32_t *>(virtio_mmio) + 0x14 / 4, convert_le(index));
    auto features = mmio_readl(static_cast<uint32_t *>(virtio_mmio) + 0x10 / 4);
    return convert_le(features);
}
void mmio_set_driver_features(uint32_t index, uint32_t value)
{
    assert(virtio_mmio);
    mmio_writel(static_cast<uint32_t *>(virtio_mmio) + 0x24 / 4, convert_le(index));
    mmio_writel(static_cast<uint32_t *>(virtio_mmio) + 0x20 / 4, convert_le(value));
}
uint32_t mmio_driver_get_features(uint32_t index)
{
    assert(virtio_mmio);
    mmio_writel(static_cast<uint32_t *>(virtio_mmio) + 0x24 / 4, convert_le(index));
    auto features = mmio_readl(static_cast<uint32_t *>(virtio_mmio) + 0x20 / 4);
    return convert_le(features);
}
uint8_t mmio_config_generation()
{
    assert(virtio_mmio);
    return mmio_readb(static_cast<uint8_t *>(virtio_mmio) + 0xfc);
}
void mmio_queue_select(uint16_t index)
{
    assert(virtio_mmio);
    mmio_writel(static_cast<uint32_t *>(virtio_mmio) + 0x30 / 4, convert_le(index));
}
uint16_t mmio_num_virtqueues()
{
    assert(virtio_mmio);
    // Virtio-MMIO does not provide a global queue count.  Queue 0 must exist
    // for the current virtio-blk implementation.
    mmio_queue_select(0);
    auto max_size = mmio_readl(static_cast<uint32_t *>(virtio_mmio) + 0x34 / 4);
    return convert_le(max_size) ? 1 : 0;
}
uint16_t mmio_queue_size()
{
    assert(virtio_mmio);
    auto size = mmio_readl(static_cast<uint32_t *>(virtio_mmio) + 0x34 / 4);
    return convert_le(static_cast<uint16_t>(size));
}
void mmio_queue_set_desc(uint64_t addr)
{
    assert(virtio_mmio);
    auto [low, high] = split_le(addr);
    mmio_writel(static_cast<uint32_t *>(virtio_mmio) + 0x80 / 4, low);
    mmio_writel(static_cast<uint32_t *>(virtio_mmio) + 0x84 / 4, high);
}
void mmio_queue_set_driver(uint64_t addr)
{
    assert(virtio_mmio);
    auto [low, high] = split_le(addr);
    mmio_writel(static_cast<uint32_t *>(virtio_mmio) + 0x90 / 4, low);
    mmio_writel(static_cast<uint32_t *>(virtio_mmio) + 0x94 / 4, high);
}
void mmio_queue_set_device(uint64_t addr)
{
    assert(virtio_mmio);
    auto [low, high] = split_le(addr);
    mmio_writel(static_cast<uint32_t *>(virtio_mmio) + 0xa0 / 4, low);
    mmio_writel(static_cast<uint32_t *>(virtio_mmio) + 0xa4 / 4, high);
}
void mmio_queue_set_size(uint16_t size)
{
    mmio_writel(static_cast<uint32_t *>(virtio_mmio) + 0x38 / 4, convert_le(size));
}
uint16_t mmio_queue_notify_offset()
{
    return 0; // Not applicable for MMIO
}
void mmio_notify_queue(uint16_t notify_off, uint16_t queue_index)
{
    assert(virtio_mmio);
    (void)notify_off; // Not applicable for MMIO
    mmio_writel(static_cast<uint32_t *>(virtio_mmio) + 0x50 / 4, convert_le(queue_index));
}
void mmio_queue_set_enable(uint16_t enable)
{
    assert(virtio_mmio);
    mmio_writel(static_cast<uint32_t *>(virtio_mmio) + 0x44 / 4, convert_le(enable));
}

uint16_t num_virtqueues()
{
    return virtio_mmio ? mmio_num_virtqueues() : pci_num_virtqueues();
}
void queue_select(uint16_t index)
{
    virtio_mmio ? mmio_queue_select(index) : pci_queue_select(index);
}
uint16_t queue_size()
{
    return virtio_mmio ? mmio_queue_size() : pci_queue_size();
}
void queue_set_desc(uint64_t addr)
{
    virtio_mmio ? (void)mmio_queue_set_desc(addr) : pci_queue_set_desc(addr);
}
void queue_set_driver(uint64_t addr)
{
    virtio_mmio ? (void)mmio_queue_set_driver(addr) : pci_queue_set_driver(addr);
}
void queue_set_device(uint64_t addr)
{
    virtio_mmio ? (void)mmio_queue_set_device(addr) : pci_queue_set_device(addr);
}
void queue_set_size(uint16_t size)
{
    virtio_mmio ? (void)mmio_queue_set_size(size) : pci_queue_set_size(size);
}
uint16_t queue_notify_offset()
{
    return virtio_mmio ? mmio_queue_notify_offset() : pci_queue_notify_offset();
}
void notify_queue(uint16_t notify_off, uint16_t queue_index)
{
    virtio_mmio ? (void)mmio_notify_queue(notify_off, queue_index) : pci_notify_queue(notify_off, queue_index);
}
void queue_enable()
{
    virtio_mmio ? (void)mmio_queue_set_enable(1) : pci_queue_set_enable(1);
}
uint32_t get_status()
{
    return virtio_mmio ? mmio_readl(static_cast<uint32_t *>(virtio_mmio) + 0x70/4) : virtio_common->read8(0x14);
}
void set_status(uint8_t status)
{
    if (virtio_mmio) {
        mmio_writel(static_cast<uint32_t *>(virtio_mmio) + 0x70/4, status);
    } else {
        virtio_common->write8(0x14, status);
    }
}

uint16_t num_queues = 0;
size_t created_queues = 0;

} // namespace

using namespace pmos;

pmos::async::detached_task handle_interrupts(pmos::ReceiveRight int_right)
{
    while (1) {
        auto msg = co_await dispatcher->get_message(int_right);
        if (!msg) {
            fprintf(stderr, "ahcid: Failed to get message: %i\n", msg.error());
            exit(1);
        }

        auto request = (IPC_Generic_Msg *)msg->data.data();
        switch (request->type) {
        case IPC_Kernel_Interrupt_NUM: {
            uint32_t status = 0;
            if (virtio_mmio) {
                status = convert_le(mmio_readl(static_cast<uint32_t *>(virtio_mmio) + 0x60 / 4));
                mmio_writel(static_cast<uint32_t *>(virtio_mmio) + 0x64 / 4, convert_le(status));
            } else {
                status = virtio_isr->read8(0);
            }
            pmos::complete_interrupt(int_right);

            if (status & 0x1) {
                for (auto queue : virtqueues) {
                    assert(queue);
                    queue->poll();
                }
            }

            if (status & 0x2) {
                std::cout << "virtio: Device configuration change interrupt!" << std::endl;
            }
        } break;
        default:
            printf("virtio: unknown message type: %i in interrupt handler!\n", request->type);
            exit(1);
            break;
        }
    }
}

pmos::async::task<bool> pmos::virtio_init(pmos::DeviceHandler *handler, pmos::PortDispatcher *dispatcher)
{
    virtio_controller = handler;
    ::dispatcher = dispatcher;

    auto device_type = co_await virtio_controller->get_device_type();
    bool result = false;
    switch (device_type) {
    case DeviceHandler::DeviceType::PCI:
        result = co_await init_pci();
        break;
    case DeviceHandler::DeviceType::Virtio:
        result = co_await init_virtio_mmio();
        break;
    default:
        std::cout << "virtio: Unsupported device type!" << std::endl;
        result = false;
    }
    if (!result) {
        std::cout << "virtio: Failed to initialize virtio controller!" << std::endl;
        co_return false;
    }

    auto r = co_await virtio_controller->register_interrupt();
    handle_interrupts(std::move(r));

    co_return true;
}

MMIOAccessor mmio_accessor;

Accessor *pmos::device_cfg()
{
    if (virtio_mmio) {
        mmio_accessor.virt_addr = static_cast<char *>(virtio_mmio) + 0x100;;
        return &mmio_accessor;
    }

    return virtio_device_cfg.get();
}

constexpr uint32_t VIRTIO_F_VERSION_1 = 1 << 0;

uint32_t pmos::device_features(uint32_t index)
{
    return virtio_mmio ? mmio_get_features(index) : pci_get_features(index);
}
uint32_t pmos::driver_get_features(uint32_t index)
{
    return virtio_mmio ? mmio_driver_get_features(index) : pci_driver_get_features(index);
}
void pmos::driver_set_features(uint32_t index, uint32_t value)
{
    if (virtio_mmio) {
        mmio_set_driver_features(index, value);
    } else {
        pci_set_driver_features(index, value);
    }
}
uint8_t pmos::config_generation()
{
    if (virtio_mmio) {
        return mmio_config_generation();
    } else {
        return pci_config_generation();
    }
}

bool pmos::negotiate_features()
{
    num_queues = num_virtqueues();

    uint32_t features = device_features(1);
    if (!(features & VIRTIO_F_VERSION_1)) {
        std::cout << "virtio: Device does not support virtio 1.0!" << std::endl;
        return false;
    }

    auto driver_features = driver_get_features(1);
    driver_features |= VIRTIO_F_VERSION_1;
    driver_set_features(1, driver_features);

    auto status = get_status();
    if (status & DEVICE_NEEDS_RESET) {
        std::cout << "virtio: DEVICE_NEEDS_RESET!" << std::endl;
        return false;
    }

    set_status(status | FEATURES_OK);
    status = get_status();
    if (!(status & FEATURES_OK)) {
        std::cout << "virtio: Device rejected the features" << std::endl;
        return false;
    }

    return true;
}

Virtqueue *Virtqueue::create(uint16_t size)
{
    if (created_queues >= num_queues) {
        std::cout << "virtio: Exceeded the number of virtqueues supported by the device!" << std::endl;
        return nullptr;
    }
    uint16_t idx = created_queues++;

    auto queue = std::unique_ptr<Virtqueue>(new Virtqueue());
    if (!queue)
        return nullptr;

    // Init one virtqueue
    queue_select(idx);
    const uint16_t queue_size = ::queue_size();
    if (queue_size < 1) {
        std::cout << "virtio: Virtqueue " << idx << " has size 0!" << std::endl;
        return nullptr;
    }

    const auto page_size = getpagesize();

    const uint16_t wanted_size = std::min<uint16_t>(queue_size, size);
    queue->size = wanted_size;

    const size_t queue_size_bytes = wanted_size * sizeof(virtq_desc);
    const size_t size_aligned = (queue_size_bytes + page_size - 1) & ~(page_size - 1);

    void *desc_virt = nullptr;
    auto region = create_normal_region(0, nullptr, size_aligned, PROT_READ | PROT_WRITE | CREATE_FLAG_DMA);
    if ((long)region.result < 0) {
        std::cout << "virtio: Failed to allocate memory for virtqueue " << idx << std::endl;
        return nullptr;
    }
    desc_virt = region.virt_addr;
    pmos::utility::scope_guard cleanup_region([=]() {
        munmap(region.virt_addr, size_aligned);
    });

    size_t available_ring_size_bytes = (wanted_size * 2) + 6;
    size_t available_ring_size_aligned = (available_ring_size_bytes + page_size - 1) & ~(page_size - 1);
    void *avail_virt = nullptr;
    region = create_normal_region(0, nullptr, available_ring_size_aligned, PROT_READ | PROT_WRITE | CREATE_FLAG_DMA);
    if ((long)region.result < 0) {
        std::cout << "virtio: Failed to allocate memory for virtqueue " << idx << " available ring" << std::endl;
        return nullptr;
    }
    avail_virt = region.virt_addr;
    pmos::utility::scope_guard cleanup_avail_region([=]() {
        munmap(region.virt_addr, available_ring_size_aligned);
    });

    size_t used_ring_size_bytes = (wanted_size * 8) + 6;
    size_t used_ring_size_aligned = (used_ring_size_bytes + page_size - 1) & ~(page_size - 1);
    void *used_virt = nullptr;
    region = create_normal_region(0, nullptr, used_ring_size_aligned, PROT_READ | PROT_WRITE | CREATE_FLAG_DMA);
    if ((long)region.result < 0) {
        std::cout << "virtio: Failed to allocate memory for virtqueue " << idx << " used ring" << std::endl;
        return nullptr;
    }
    used_virt = region.virt_addr;
    pmos::utility::scope_guard cleanup_used_region([=]() {
        munmap(region.virt_addr, used_ring_size_aligned);
    });

    auto desc_phys = get_page_phys_address(0, desc_virt, 0);
    assert((long)desc_phys.result >= SUCCESS);
    auto avail_phys = get_page_phys_address(0, avail_virt, 0);
    assert((long)avail_phys.result >= SUCCESS);
    auto used_phys = get_page_phys_address(0, used_virt, 0);
    assert((long)used_phys.result >= SUCCESS);

    queue_set_desc(desc_phys.phys_addr);
    queue_set_driver(avail_phys.phys_addr);
    queue_set_device(used_phys.phys_addr);
    queue_set_size(wanted_size);

    queue->descr_table = desc_virt;
    queue->available_ring = avail_virt;
    queue->used_ring = used_virt;

    queue->notify_offset = queue_notify_offset();
    queue->id = idx;

    queue_enable();

    cleanup_region.dismiss();
    cleanup_avail_region.dismiss();
    cleanup_used_region.dismiss();

    queue->free_descs.reserve(wanted_size);
    for (uint16_t i = 0; i < wanted_size; ++i) {
        queue->free_descs.push_back(i);
    }

    virtqueues.push_back(queue.get());

    return queue.release();
}

bool pmos::finish_init()
{
    auto status = get_status();
    if (status & DEVICE_NEEDS_RESET) {
        std::cout << "virtio: DEVICE_NEEDS_RESET!" << std::endl;
        return false;
    }

    set_status(status | DRIVER_OK);
    status = get_status();
    if (status & DEVICE_NEEDS_RESET) {
        std::cout << "virtio: DEVICE_NEEDS_RESET!" << std::endl;
        return false;
    }
    assert(status & DRIVER_OK);

    return true;
}

pmos::async::task<uint32_t> Virtqueue::execute_chain(std::span<virtq_desc> descriptors)
{
    auto slots = co_await allocate_descriptors(descriptors.size());
    assert(slots.size() == descriptors.size());

    auto count = descriptors.size();
    if (count == 0)
        co_return 0;

    size_t i = 0;
    virtq_desc *desc_table = reinterpret_cast<virtq_desc *>(descr_table);
    for (auto d: descriptors) {
        auto id = slots[i++];
        desc_table[id] = d;
        if (i < count) {
            uint16_t flags = desc_table[id].flags;
            flags |= VIRTQ_DESC_F_NEXT;
            desc_table[id].flags = flags;
            desc_table[id].next = slots[i];
        } else {
            uint16_t flags = desc_table[id].flags;
            flags &= ~VIRTQ_DESC_F_NEXT;
            desc_table[id].flags = flags;
            desc_table[id].next = 0;
        }
    }

    auto out = co_await run_chain(slots[0]);

    return_descriptors(std::move(slots));

    co_return out;
}

pmos::async::task<std::vector<uint16_t>> Virtqueue::allocate_descriptors(size_t count)
{
    if (count == 0) {
        co_return {};
    }

    while (true) {
        if (free_descs.size() >= count) {
            auto start = free_descs.end() - count;
            std::vector<uint16_t> allocated(start, free_descs.end());
            free_descs.erase(start, free_descs.end());
            co_return allocated;
        }

        co_await WaitDescriptors(*this, count);
    }
}

void Virtqueue::return_descriptors(std::vector<uint16_t> descs)
{
    free_descs.insert(free_descs.end(), descs.begin(), descs.end());

    while (!waiters.empty()) {
        auto &waiter = waiters.front();
        if (free_descs.size() >= waiter.count) {
            waiters.erase(&waiter);
            waiter.h.resume();
        } else {
            break;
        }
    }
}

struct virtq_avail {
    le16 flags;
    uint16_t idx;
    le16 ring[];
};
static_assert(sizeof(virtq_avail) == 4);

pmos::async::task<uint32_t> Virtqueue::run_chain(uint16_t head)
{
    auto avail = reinterpret_cast<virtq_avail *>(available_ring);

    uint16_t idx = convert_le(avail->idx);
    avail->ring[idx % size] = head;
    __atomic_store_n(&avail->idx, convert_le<uint16_t>(idx + 1), __ATOMIC_RELEASE);

    dma_wmb();

    ring();

    co_return co_await AvailDescriptor(*this, head);
}

void Virtqueue::ring()
{
    notify_queue(notify_offset, id);
}

/* le32 is used here for ids for padding reasons. */
struct virtq_used_elem {
    /* Index of start of used descriptor chain. */
    le32 id;
    /* Total length of the descriptor chain which was used (written to) */
    le32 len;
};

struct virtq_used {
    #define VIRTQ_USED_F_NO_NOTIFY 1
    le16 flags;
    // le16 idx;
    uint16_t idx;
    struct virtq_used_elem ring[ /* Queue Size */];
    // le16 avail_event; /* Only if VIRTIO_F_EVENT_IDX */
};

void Virtqueue::poll()
{
    auto complete_desc = [this](uint16_t desc_id, uint32_t size) {
        auto it = avail_waiters.find(desc_id);
        assert(it != avail_waiters.end());
        it->size = size;
        avail_waiters.erase(it);
        it->h.resume();
    };

    auto used = reinterpret_cast<virtq_used *>(used_ring);

    dma_rmb();

    while (last_seen_used != convert_le(__atomic_load_n(&used->idx, __ATOMIC_ACQUIRE))) {
        dma_rmb();

        auto elem = used->ring[last_seen_used % size];
        complete_desc(static_cast<uint16_t>(elem.id), elem.len);

        last_seen_used++;
    }
}
