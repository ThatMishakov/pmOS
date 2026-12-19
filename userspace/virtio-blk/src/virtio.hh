#pragma once
#include <pmos/device_handler.hh>
#include <pmos/async/coroutines.hh>

namespace pmos {

pmos::async::task<bool> virtio_init(pmos::DeviceHandler *handler, pmos::PortDispatcher *dispatcher);

} // namespace pmos
