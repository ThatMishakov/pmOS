#pragma once

#include <stdint.h>

void virtio_init_device(uint64_t phys_addr, unsigned interrupt_vector, bool active_low, bool level_trigger);
