#include <pmos/device_handler.hh>
#include <pmos/helpers.hh>
#include <pmos/pmbus_helper.hh>
#include <pmos/async/coroutines.hh>
#include <iostream>
#include <pmos/endian.hh>

#include "virtio.hh"

using namespace pmos;

pmos::Right device_right;

pmos::Port cmd_port = pmos::Port::create().value();
auto dispatcher = pmos::PortDispatcher(cmd_port);
auto pmbus_helper = pmos::PMBUSHelper(dispatcher);

std::unique_ptr<pmos::DeviceHandler> virtio_controller = nullptr;

// pmos::async::detached_task handle_interrupts(pmos::ReceiveRight int_right)
// {
//     while (1) {
//         auto msg = co_await dispatcher.get_message(int_right);
//         if (!msg) {
//             fprintf(stderr, "ahcid: Failed to get message: %i\n", msg.error());
//             exit(1);
//         }

//         auto request = (IPC_Generic_Msg *)msg->data.data();
//         switch (request->type) {
//         case IPC_Kernel_Interrupt_NUM: {
//             // Mask all interrupts, then complete them, then handle them
//             nvme_write32(NVME_REG_INTMS, 0xffffffff);
//             pmos::complete_interrupt(int_right);

//             check_nvme_interrupts();
//         } break;
//         default:
//             printf("virtio-blk: unknown message type: %i in interrupt handler!\n", request->type);
//             exit(1);
//             break;
//         }
//     }
// }

void usage(char *name)
{
    std::cout << "virtio_blk Usage: " << name << " --right-id <ID of the right to the virtio controller>" << std::endl;
    exit(1);
}

void parse_args(int argc, char **argv)
{
    if (argc < 1)
        std::cout << "virtio_blk: empty argc!" << std::endl;
    char *name = argv[0];

    bool have_right = false;

    for (int i = 1; i < argc; ++i) {
        char *r = argv[i];

        if (!strcmp(r, "--right-id")) {
            if (have_right) {
                std::cout << "virtio_blk: Repeated --right-id" << std::endl;
                usage(name);
            }

            ++i;
            if (i >= argc) {
                std::cout << "virtio-blk: missing right ID" << std::endl;
                usage(name);
            }
            pmos_right_t right_to_device = strtoull(argv[i], NULL, 0);
            have_right = true;
            device_right = pmos::Right{right_to_device, pmos::RightType::SendMany};
        } else {
            std::cout << "Unrecognized argument " << argv[i] << std::endl;
            usage(name);
        }
    }

    if (!have_right) {
        std::cout << "virtio-blk: no right_id!" << std::endl;
        usage(name);
    }
}

constexpr uint32_t VIRTIO_BLK_F_SIZE_MAX = 1 << 1;
constexpr uint32_t VIRTIO_BLK_F_SEG_MAX = 1 << 2;
constexpr uint32_t VIRTIO_BLK_F_RO = 1 << 5;
constexpr uint32_t VIRTIO_BLK_F_BLK_SIZE = 1 << 6;

constexpr uint32_t SUPPORTED_FEATURES = VIRTIO_BLK_F_SIZE_MAX
    | VIRTIO_BLK_F_SEG_MAX
    | VIRTIO_BLK_F_RO
    | VIRTIO_BLK_F_BLK_SIZE;

bool read_only = false;
size_t size_max = 0;
size_t seg_max = 0;
uint32_t blk_size = 512;

Virtqueue *data_queue = nullptr;

pmos::async::detached_task init_device()
{
    virtio_controller = std::make_unique<pmos::DeviceHandler>(dispatcher, device_right);

    if (!co_await virtio_init(virtio_controller.get(), &dispatcher)) {
        std::cout << "virtio-blk: Failed to initialize virtio controller!" << std::endl;
        exit(1);
    }

    auto features = device_features(0);
    std::cout << "virtio-blk: Device features: 0x" << std::hex << features << std::dec << std::endl;

    features &= SUPPORTED_FEATURES;

    std::cout << "virtio-blk: Negotiated features: 0x" << std::hex << features << std::dec << std::endl;
    driver_set_features(0, features);

    auto cfg = device_cfg();
    if (!cfg) {
        std::cout << "virtio-blk: Failed to access device configuration!" << std::endl;
        exit(1);
    }

    if (features & VIRTIO_BLK_F_SIZE_MAX) {
        size_max = convert_le(cfg->read32(0x08));
        std::cout << "virtio-blk: Device size max: " << size_max << " bytes" << std::endl;
    }
    if (features & VIRTIO_BLK_F_SEG_MAX) {
        seg_max = convert_le(cfg->read32(0x0c));
        std::cout << "virtio-blk: Device segment max: " << seg_max << std::endl;
        if (seg_max < 1) {
            std::cout << "virtio-blk: Device segment max is too small!" << std::endl;
            exit(1);
        }
    }

    if (features & VIRTIO_BLK_F_BLK_SIZE) {
        blk_size = convert_le(cfg->read32(0x14));
    }
    std::cout << "virtio-blk: Device block size: " << blk_size << " bytes" << std::endl;

    uint32_t capacity_low, capacity_high;
    uint8_t generation;
    do {
        generation = config_generation();
        capacity_low = convert_le(cfg->read32(0x0));
        capacity_high = convert_le(cfg->read32(0x4));
    } while (generation != config_generation());
    uint64_t capacity = ((uint64_t)capacity_high << 32) | capacity_low;
    std::cout << "virtio-blk: Device capacity: " << capacity << " sectors (" << (capacity * 512) << " bytes)" << std::endl;

    if (features & VIRTIO_BLK_F_RO) {
        std::cout << "virtio-blk: Device is read-only!" << std::endl;
        read_only = true;
    }

    if (!negotiate_features()) {
        std::cout << "virtio-blk: Failed to negotiate features!" << std::endl;
        exit(1);
    }

    std::cout << "virtio-blk: FEATURES_OK!" << std::endl;

    data_queue = Virtqueue::create();
    if (!data_queue) {
        std::cout << "virtio-blk: Failed to create data virtqueue!" << std::endl;
        exit(1);
    }

    if (!finish_init()) {
        std::cout << "virtio-blk: Failed to finish initialization!" << std::endl;
        exit(1);
    }

    std::cout << "virtio-blk: Initialization complete!" << std::endl;
}

int main(int argc, char **argv)
{
    printf("virtio-blk started...\n");
    parse_args(argc, argv);

    init_device();

    // init_timer();
    // nvme_handle();
    // nvme_controller_main();

    dispatcher.dispatch().value();

    printf("!!! virtio-blk: Exiting... !!!\n");
}
