#pragma once
#include <pmos/device_handler.hh>
#include <pmos/async/coroutines.hh>

namespace pmos {

pmos::async::task<bool> virtio_init(pmos::DeviceHandler *handler, pmos::PortDispatcher *dispatcher);

uint32_t device_features(uint32_t index);
void driver_set_features(uint32_t index, uint32_t value);
uint32_t driver_get_features(uint32_t index);

bool negotiate_features();

struct Accessor {
    virtual uint8_t read8(unsigned offset_bytes) = 0;
    virtual uint32_t read32(unsigned offset_bytes) = 0;

    virtual void write8(unsigned offset_bytes, uint8_t value) = 0;
    virtual void write32(unsigned offset_bytes, uint32_t value) = 0;
    virtual ~Accessor() = default;
};

Accessor *device_cfg();
uint8_t config_generation();

} // namespace pmos
