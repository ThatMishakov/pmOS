#include "virtio.h"
#include <acpi.h>
#include <stdio.h>

struct ACPIRes {
    uint64_t phys_addr;
    uint32_t gsi;
    bool active_low;
    bool level_trigger;

    bool have_phys_addr;
    bool have_gsi;
};

static uacpi_iteration_decision find_virtio_resources(void *ctx, uacpi_resource *resource)
{
    struct ACPIRes *res = ctx;

    switch (resource->type) {
    case UACPI_RESOURCE_TYPE_IRQ: {
        uacpi_resource_irq *irq = &resource->irq;
        if (irq->num_irqs < 1) {
            printf("virtio: Unexpected number of IRQs: %i\n", irq->num_irqs);
            break;
        }
        if (res->have_gsi)
            break;
        res->gsi = irq->irqs[0];
        res->active_low = irq->polarity == UACPI_POLARITY_ACTIVE_LOW;
        res->level_trigger = irq->triggering == UACPI_TRIGGERING_LEVEL;
        res->have_gsi = true;
    } break;
    case UACPI_RESOURCE_TYPE_EXTENDED_IRQ: {
        uacpi_resource_extended_irq *irq = &resource->extended_irq;
        if (irq->num_irqs < 1) {
            printf("virtio: Unexpected number of IRQs: %i\n", irq->num_irqs);
            break;
        }
        if (res->have_gsi)
            break;
        res->gsi = irq->irqs[0];
        res->active_low = irq->polarity == UACPI_POLARITY_ACTIVE_LOW;
        res->level_trigger = irq->triggering == UACPI_TRIGGERING_LEVEL;
        res->have_gsi = true;
    } break;

    case UACPI_RESOURCE_TYPE_FIXED_MEMORY32: {
        auto *mem = &resource->fixed_memory32;
        if (res->have_phys_addr)
            break;
        res->phys_addr = mem->address;
        res->have_phys_addr = true;
    } break;
    case UACPI_RESOURCE_TYPE_ADDRESS32: {
        auto *mem = &resource->address32;
        if (mem->common.type != UACPI_RANGE_MEMORY)
            break;
        if (res->have_phys_addr)
            break;
        res->phys_addr = mem->minimum;
        res->have_phys_addr = true;
    } break;
    case UACPI_RESOURCE_TYPE_ADDRESS64: {
        auto *mem = &resource->address64;
        if (mem->common.type != UACPI_RANGE_MEMORY)
            break;
        if (res->have_phys_addr)
            break;
        res->phys_addr = mem->minimum;
        res->have_phys_addr = true;
    } break;
    case UACPI_RESOURCE_TYPE_MEMORY32: {
        auto *mem = &resource->memory32;
        if (res->have_phys_addr)
            break;
        res->phys_addr = mem->minimum;
        res->have_phys_addr = true;
    } break;

    default:
        break;
    }

    if (res->have_phys_addr && res->have_gsi)
        return UACPI_ITERATION_DECISION_BREAK;
    return UACPI_ITERATION_DECISION_CONTINUE;
}

static int match_virtio_pnp(uacpi_namespace_node *node, uacpi_namespace_node_info *)
{
    struct ACPIRes res = {};

    uacpi_status result = uacpi_for_each_device_resource(node, "_CRS", find_virtio_resources, &res);
    if (result != UACPI_STATUS_OK) {
        printf("Failed to get resources for Virtio MMIO device\n");
        goto done;
    }

    if (!res.have_phys_addr || !res.have_gsi) {
        printf("Virtio MMIO device missing required resources\n");
        goto done;
    }

    virtio_init_device(res.phys_addr, res.gsi, res.active_low, res.level_trigger);
done:
    return UACPI_ITERATION_DECISION_CONTINUE;
}

static const char *const virtio_pnp_ids[] = {
    "LNRO0005",
    NULL,
};

static acpi_driver virtio_driver = {
    .device_name = "Virtio MMIO Device",
    .pnp_ids = virtio_pnp_ids,
    .device_probe = match_virtio_pnp,
};

__attribute__((constructor)) static void register_virtio_driver(void)
{
    acpi_register_driver(&virtio_driver);
}
