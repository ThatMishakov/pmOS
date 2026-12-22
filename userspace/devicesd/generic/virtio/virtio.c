#include <stdio.h>
#include <phys_map/phys_map.h>
#include <endian.h>
#include <pmos/io.h>
#include <inttypes.h>
#include <pmos/pmbus_helper.h>
#include <string.h>
#include <pmos/ipc.h>
#include "virtio.h"

extern pmos_port_t main_port;

extern struct pmos_msgloop_data main_msgloop_data;
extern struct pmbus_helper *pmbus_helper;

constexpr size_t virtio_device_size = 0x200;

struct VirtioDevice {
    uint64_t phys_addr;
    uint32_t gsi;
    uint32_t version;
    uint32_t device_id;
    uint32_t vendor_id;
    bool active_low;
    bool level_trigger;

    pmos_right_t device_right;
    pmos_right_t receive_right;

    pmos_msgloop_tree_node_t msgloop_node;
};

static pmos_bus_object_t *make_object(const struct VirtioDevice *device)
{
    pmos_bus_object_t *obj = pmos_bus_object_create();
    if (!obj)
        return NULL;

    char buff[128];
    snprintf(buff, sizeof(buff), "virtio_mmio@%016" PRIx64, device->phys_addr);
    if (!pmos_bus_object_set_name(obj, buff)) {
        fprintf(stderr, "devicesd: Failed to set name for Virtio MMIO device\n");
        goto error;
    }

    if (!pmos_bus_object_set_property_string(obj, "device_type", "virtio-mmio")) {
        fprintf(stderr, "devicesd: Failed to set device_type for Virtio MMIO device\n");
        goto error;
    }

    if (!pmos_bus_object_set_property_integer(obj, "phys_addr", device->phys_addr)) {
        fprintf(stderr, "devicesd: Failed to set phys_addr for Virtio MMIO device\n");
        goto error;
    }

    if (!pmos_bus_object_set_property_integer(obj, "version", device->version)) {
        fprintf(stderr, "devicesd: Failed to set version for Virtio MMIO device\n");
        goto error;
    }

    if (!pmos_bus_object_set_property_integer(obj, "device_id", device->device_id)) {
        fprintf(stderr, "devicesd: Failed to set device_id for Virtio MMIO device\n");
        goto error;
    }

    if (!pmos_bus_object_set_property_integer(obj, "vendor_id", device->vendor_id)) {
        fprintf(stderr, "devicesd: Failed to set vendor_id for Virtio MMIO device\n");
        goto error;
    }

    return obj;    
error:
    pmos_bus_object_free(obj);
    return NULL;
}

static int device_callback(Message_Descriptor *desc, void *msg_buff, pmos_right_t *reply_right,
                     pmos_right_t *other_rights, void *, struct pmos_msgloop_data *);

void virtio_register_callback(int status, uint64_t sequence_number, void *ctx, struct pmbus_helper *)
{
    struct VirtioDevice *d = ctx;
    if (status < 0) {
        printf("devicesd: Failed to register Virtio MMIO device at phys_addr 0x%" PRIx64 ", error: %i\n", d->phys_addr, status);
    } else {
        printf("devicesd: Published Virtio MMIO device at phys_addr 0x%" PRIx64 ", sequence: %" PRIu64 "\n", d->phys_addr, sequence_number);
    }
}

static void publish_virtio_device(struct VirtioDevice *device)
{
    printf("devicesd: Virtio MMIO device found at phys_addr 0x%" PRIx64 ", version: %" PRIu32 ", device_id: %" PRIu32 ", vendor_id: %" PRIu32 ", gsi: %" PRIu32 "\n",
           device->phys_addr, device->version, device->device_id, device->vendor_id, device->gsi);

    pmos_bus_object_t *bus_object = NULL;

    right_request_t req = create_right(main_port, &device->receive_right, 0);
    if (req.result) {
        fprintf(stderr, "devicesd: Failed to create right for Virtio MMIO device: %i (%s)\n", (int)req.result, strerror(-req.result));
        return;
    }
    device->device_right = req.right;

    bus_object = make_object(device);
    if (!bus_object) {
        fprintf(stderr, "devicesd: Failed to create bus object for Virtio MMIO device\n");
        return;
    }

    if (!pmbus_helper) {
        fprintf(stderr, "devicesd: Can't publish Virtio MMIO device: no pmbus helper\n");
        goto end;
    }

    pmos_msgloop_node_set(&device->msgloop_node, device->receive_right, device_callback, device);
    pmos_msgloop_insert(&main_msgloop_data, &device->msgloop_node);

    req = dup_right(req.right);
    if (req.result) {
        fprintf(stderr, "devicesd: Failed to dup right for Virtio MMIO device: %i (%s)\n", (int)req.result, strerror(-req.result));
        goto end;
    }

    int result = pmbus_helper_publish(pmbus_helper, bus_object, req.right, virtio_register_callback, device);
    bus_object = NULL;
    if (result < 0) {
        fprintf(stderr, "devicesd: Failed to publish Virtio MMIO device: %i (%s)\n", result, strerror(-result));
        return;
    }

end:
    pmos_bus_object_free(bus_object);
}

void virtio_init_device(uint64_t phys_addr, unsigned interrupt_vector, bool active_low, bool level_trigger)
{
    auto virt_addr = map_phys(phys_addr, virtio_device_size);
    if (!virt_addr) {
        printf("virtio: Failed to map virtio device at physical address 0x%" PRIx64 "\n", phys_addr);
        return;
    }

    uint32_t *regs = virt_addr;
    auto magic = mmio_readl(regs + 0);
    if (le32toh(magic) == 0x74726976) {
        auto version = le32toh(mmio_readl(regs + 1));
        auto device_id = le32toh(mmio_readl(regs + 2));
        auto vendor_id = le32toh(mmio_readl(regs + 3));

        if (device_id == 0)
            goto done;

        struct VirtioDevice *device = calloc(sizeof(*device), 1);
        if (!device) {
            printf("virtio: Failed to allocate memory for virtio device structure\n");
            goto done;
        }

        device->phys_addr = phys_addr;
        device->gsi = interrupt_vector;
        device->version = version;
        device->device_id = device_id;
        device->vendor_id = vendor_id;
        device->active_low = active_low;
        device->level_trigger = level_trigger;

        publish_virtio_device(device);
    } else if (be32toh(magic) == 0x74726976) {
        auto version = be32toh(mmio_readl(regs + 1));
        auto device_id = be32toh(mmio_readl(regs + 2));
        auto vendor_id = be32toh(mmio_readl(regs + 3));

        if (device_id == 0)
            goto done;

        struct VirtioDevice *device = calloc(sizeof(*device), 1);
        if (!device) {
            printf("virtio: Failed to allocate memory for virtio device structure\n");
            goto done;
        }

        device->phys_addr = phys_addr;
        device->gsi = interrupt_vector;
        device->version = version;
        device->device_id = device_id;
        device->vendor_id = vendor_id;
        device->active_low = active_low;
        device->level_trigger = level_trigger;

        publish_virtio_device(device);
    }
done:
    unmap_phys(virt_addr, virtio_device_size);
}

static int device_callback(Message_Descriptor *desc, void *msg_buff, pmos_right_t *reply_right,
                     pmos_right_t *other_rights, void *ctx, struct pmos_msgloop_data *)
{
    struct VirtioDevice *device = ctx;

    if (desc->size < IPC_MIN_SIZE) {
        printf("devicesd: Received message which is too small for Virtio device at 0x%" PRIx64 "\n", device->phys_addr);
        return PMOS_MSGLOOP_CONTINUE;
    }

    IPC_Generic_Msg *msg = (IPC_Generic_Msg *)msg_buff;
    switch (msg->type) {
    default:
        fprintf(stderr, "Received message with unknown type %i for Virtio device at 0x%" PRIx64 "\n", msg->type,
                device->phys_addr);
        break;
    }


    return PMOS_MSGLOOP_CONTINUE;
}
