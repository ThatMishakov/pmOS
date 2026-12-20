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

} // namespace

using namespace pmos;

pmos::async::task<bool> pmos::virtio_init(pmos::DeviceHandler *handler, pmos::PortDispatcher *dispatcher)
{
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

Accessor *pmos::device_cfg()
{
    return virtio_device_cfg.get();
}

constexpr uint32_t VIRTIO_F_VERSION_1 = 1 << 0;

uint32_t pmos::device_features(uint32_t index)
{
    return pci_get_features(index);
}
uint32_t pmos::driver_get_features(uint32_t index)
{
    return pci_driver_get_features(index);
}
void pmos::driver_set_features(uint32_t index, uint32_t value)
{
    pci_set_driver_features(index, value);
}
uint8_t pmos::config_generation()
{
    return pci_config_generation();
}

bool pmos::negotiate_features()
{
    uint32_t features = pci_get_features(1);
    if (!(features & VIRTIO_F_VERSION_1)) {
        std::cout << "virtio: Device does not support virtio 1.0!" << std::endl;
        return false;
    }

    auto driver_features = driver_get_features(1);
    driver_features |= VIRTIO_F_VERSION_1;
    pci_set_driver_features(1, driver_features);

    auto status = virtio_common->read8(0x14);
    if (status & DEVICE_NEEDS_RESET) {
        std::cout << "virtio: DEVICE_NEEDS_RESET!" << std::endl;
        return false;
    }

    virtio_common->write8(0x14, status | FEATURES_OK);
    status = virtio_common->read8(0x14);
    if (!(status & FEATURES_OK)) {
        std::cout << "virtio: Device rejected the features" << std::endl;
        return false;
    }

    return true;
}
