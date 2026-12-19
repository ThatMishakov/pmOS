#include "virtio.hh"
#include <iostream>
#include <pmos/io.h>
#include <cassert>
#include <pmos/memory.h>
#include <sys/mman.h>
#include <pmos/endian.hh>

using namespace pmos;

constexpr uint8_t VIRTIO_PCI_CAP_COMMON_CFG = 1;
constexpr uint8_t VIRTIO_PCI_CAP_NOTIFY_CFG = 2;
constexpr uint8_t VIRTIO_PCI_CAP_ISR_CFG    = 3;
constexpr uint8_t VIRTIO_PCI_CAP_DEVICE_CFG = 4;
constexpr uint8_t VIRTIO_PCI_CAP_PCI_CFG    = 5;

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

pmos::DeviceHandler *virtio_controller = nullptr;
pmos::PortDispatcher *dispatcher = nullptr;

struct PCIBar {
    void *virt_addr;
    uint64_t size;
};

std::array<std::optional<PCIBar>, 6> pci_bars = {};

struct Accessor {
    virtual uint8_t read8(unsigned offset_bytes) = 0;
    virtual uint32_t read32(unsigned offset_bytes) = 0;

    virtual void write8(unsigned offset_bytes, uint8_t value) = 0;
    virtual void write32(unsigned offset_bytes, uint32_t value) = 0;
    virtual ~Accessor() = default;
};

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
        uint32_t read32(unsigned offset) override {
            return mmio_readl(reinterpret_cast<uint32_t *>(virt_addr) + offset/4);
        }
        void write8(unsigned offset, uint8_t value) override {
            mmio_writeb(reinterpret_cast<uint8_t *>(virt_addr) + offset, value);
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
std::unique_ptr<Accessor> virtio_isr;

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
            break;
        }
        case VIRTIO_PCI_CAP_ISR_CFG: {
            if (virtio_isr)
                continue;
            virtio_isr = co_await parse_capability(cap);
            break;
        }
        case VIRTIO_PCI_CAP_DEVICE_CFG: {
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
    virtio_common->write8(0x14, 1);

    // DRIVER
    virtio_common->write8(0x14, 1 | 2);

    co_return true;
}

} // namespace

using namespace pmos;

pmos::async::task<bool> pmos::virtio_init(pmos::DeviceHandler *handler, pmos::PortDispatcher *dispatcher)
{
    bool result = true;

    virtio_controller = handler;
    ::dispatcher = dispatcher;

    auto device_type = co_await virtio_controller->get_device_type();
    switch (device_type) {
    case DeviceHandler::DeviceType::PCI:
        co_return co_await init_pci();
        break;
    default:
        std::cout << "virtio: Unsupported device type!" << std::endl;
        co_return false;
    }
}
