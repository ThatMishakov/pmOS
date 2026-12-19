#include <pmos/device_handler.hh>
#include <pmos/helpers.hh>
#include <pmos/pmbus_helper.hh>
#include <pmos/async/coroutines.hh>
#include <iostream>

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

pmos::async::detached_task init_device()
{
    virtio_controller = std::make_unique<pmos::DeviceHandler>(dispatcher, device_right);

    if (!co_await virtio_init(virtio_controller.get(), &dispatcher)) {
        std::cout << "virtio-blk: Failed to initialize virtio controller!" << std::endl;
        exit(1);
    }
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
