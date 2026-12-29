#include "ext2.hh"
#include "block.hh"
#include <iostream>
#include <pmos/helpers.hh>
#include <pmos/ipc.h>

pmos::Port cmd_port = pmos::Port::create().value();
auto dispatcher = pmos::PortDispatcher(cmd_port);

enum class RunType {
    Unknown,
    Probe,
    Mount,
};

RunType run_type = RunType::Unknown;
char *name = nullptr;

pmos::Right disk_right;
pmos::Right reply_right;

uint64_t disk_sector_count = 0;
uint32_t disk_logical_sector_size = 0;
uint32_t disk_physical_sector_size = 0;

pmos::async::task<void> get_disk_description()
{
    IPC_Disk_Describe request = {
        .type = IPC_Disk_Describe_NUM,
        .flags = 0,
    };

    auto result = send_message_right_one(disk_right, request, {&cmd_port, pmos::RightType::SendOnce}, false);
    if (!result) {
        std::cerr << "ext2fs: Failed to send IPC_Disk_Describe message: " << result.error().first << std::endl;
        exit(1);
    }

    auto msg = co_await dispatcher.get_message(result.value());
    if (msg->data.size() < sizeof(IPC_Disk_Describe_Reply)) {
        std::cerr << "ext2fs: Received message too small for IPC_Disk_Describe_Reply" << std::endl;
        exit(1);
    }

    auto reply = reinterpret_cast<IPC_Disk_Describe_Reply *>(msg->data.data());
    if (reply->type != IPC_Disk_Describe_Reply_NUM) {
        std::cerr << "ext2fs: Received message with unexpected type " << reply->type << std::endl;
        exit(1);
    }

    if (reply->result_code != 0) {
        std::cerr << "ext2fs: Received IPC_Disk_Describe_Reply with error code " << reply->result_code << std::endl;
        exit(1);
    }

    disk_sector_count = reply->sector_count;
    disk_logical_sector_size = reply->logical_sector_size;
    disk_physical_sector_size = reply->physical_sector_size;

    std::cout << "ext2fs: Disk sector count " << disk_sector_count << ", logical sector size " << disk_logical_sector_size << ", physical sector size " << disk_physical_sector_size << std::endl;
    co_return;
}

Ext2Superblock superblock;

pmos::async::detached_task init_ext2fs()
{
    co_await get_disk_description();

    if (run_type == RunType::Probe) {
        std::cout << "ext2fs: Probing disk..." << std::endl;
        // TODO
    }
}

void usage(char *name)
{
    std::cout << "ext2fs Usage: " << name << " --probe|--mount --disk <disk right> --reply <reply right>" << std::endl;
    exit(1);
}

void parse_args(int argc, char **argv)
{
    if (argc < 1) {
        std::cout << "ext2fs: empty argc!" << std::endl;
        exit(1);
    }
    name = argv[0];
    
    for (int i = 1; i < argc; ++i) {
        char *r = argv[i];

        if (!strcmp(r, "--probe")) {
            if (run_type != RunType::Unknown) {
                std::cout << "ext2fs: Repeated --probe or --mount" << std::endl;
                exit(1);
            }
            run_type = RunType::Probe;
        } else if (!strcmp(r, "--mount")) {
            if (run_type != RunType::Unknown) {
                std::cout << "ext2fs: Repeated --probe or --mount" << std::endl;
                exit(1);
            }
            run_type = RunType::Mount;
        } else if (!strcmp(r, "--disk")) {
            ++i;
            if (i >= argc) {
                std::cout << "ext2fs: missing disk right ID" << std::endl;
                usage(name);
            }
            auto result = pmos::Right::from(atoi(argv[i]));
            if (!result) {
                std::cout << "ext2fs: invalid disk right ID" << std::endl;
                // usage(name);
                exit(1);
            }
            disk_right = std::move(result.value());
        } else if (!strcmp(r, "--reply")) {
            ++i;
            if (i >= argc) {
                std::cout << "ext2fs: missing reply right ID" << std::endl;
                usage(name);
            }
            auto result = pmos::Right::from(atoi(argv[i]));
            if (!result) {
                std::cout << "ext2fs: invalid reply right ID" << std::endl;
                // usage(name);
                exit(1);
            }
            reply_right = std::move(result.value());
        } else {
            std::cout << "Unrecognized argument " << argv[i] << std::endl;
            exit(1);
        }
    }
}

int main(int argc, char **argv)
{
    parse_args(argc, argv);

    std::cout << "ext2fs: Starting ext2 filesystem handler..." << std::endl;

    init_ext2fs();

    dispatcher.dispatch();

    return 0;
}
