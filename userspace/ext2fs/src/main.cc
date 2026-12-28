#include "ext2.hh"
#include "block.hh"
#include <iostream>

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

    return 0;
}
