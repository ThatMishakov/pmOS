#include "port.hh"

#include <cassert>
#include <cinttypes>
#include <errno.h>
#include <memory>
#include <pmos/memory.h>
#include <pmos/utility/scope_guard.hh>
#include <system_error>
#include <unordered_map>
#include <cstring>
#include <cstdlib>
#include <unistd.h>
#include <pmos/disk_handler.hh>
#include <expected>

extern pmos::Right device_right;
extern pmos::PortDispatcher dispatcher;
extern pmos::PMBUSHelper pmbus_helper;

extern std::string pci_string;

uint64_t align_to_page(uint64_t size) { 
    uint64_t page_size = getpagesize();
    return (size + page_size - 1) & ~(page_size - 1);
}

pmos::async::task<std::expected<pmos::Right, int>> handle_disk_read(AHCIPort &disk_port, uint64_t sector_start, uint64_t sector_count, size_t sector_size)
{
    auto size         = sector_count * sector_size;
    auto size_aligned = align_to_page(size);

    auto res = pmos::create_mem_object_noexcept(size_aligned, CREATE_FLAG_DMA | CREATE_FLAG_ALLOW_DISCONTINUOUS);
    if (!res) {
        co_return std::unexpected(res.error());
    }

    auto object = std::move(res.value());
    // RAII takes care of cleaning up the object if we fail before replying

    try {
        // Casually try to read the disk
        uint64_t bytes_read = 0;

        auto [result, phys_addr] = get_page_phys_address_from_object(object.get(), 0, 0);
        if (result != SUCCESS) {
            printf("Error reading page from object\n");
            co_return std::unexpected(result);
        }

        auto page_size                = 4096; // TODO: don't hardcode this
        phys_addr_t current_phys_addr = phys_addr;
        uint64_t phys_addr_of_offset  = 0;
        while (bytes_read < size) {
            Command cmd = co_await Command::prepare(disk_port);

            uint64_t offset            = phys_addr_of_offset;
            uint64_t pushed_max_offset = offset;
            uint64_t start_offset      = offset;
            while (!cmd.prdt_full() and pushed_max_offset < size and
                   (offset - start_offset) / sector_size < 0xffff) {
                while (offset < size) {
                    if (offset == phys_addr_of_offset && offset + page_size >= size) {
                        cmd.prdt_push(
                            {.data_base       = current_phys_addr,
                             .rsv0            = 0,
                             .data_base_count = static_cast<uint32_t>(size - pushed_max_offset - 1),
                             .rsv1            = 0,
                             .interrupt_on_completion = 0});
                        pushed_max_offset = size;
                        break;
                    } else if (offset == phys_addr_of_offset) {
                        offset += page_size;
                    } else {
                        auto [result, phys_addr] =
                            get_page_phys_address_from_object(object.get(), offset, 0);
                        if (result != SUCCESS) {
                            co_return std::unexpected(result);
                        }

                        bool too_much_for_prdt =
                            offset - phys_addr_of_offset + page_size > PRDT::MAX_BYTES;
                        // This part is questionable...
                        bool too_many_sectors =
                            (offset - start_offset) / sector_size >= 0xffff;

                        if (current_phys_addr + offset - phys_addr_of_offset == phys_addr &&
                            !(too_much_for_prdt || too_many_sectors)) {
                            offset += page_size;
                            continue;
                        }

                        cmd.prdt_push({.data_base = current_phys_addr,
                                       .rsv0      = 0,
                                       .data_base_count =
                                           static_cast<uint32_t>(offset - phys_addr_of_offset - 1),
                                       .rsv1                    = 0,
                                       .interrupt_on_completion = 0});

                        current_phys_addr   = phys_addr;
                        phys_addr_of_offset = offset;
                        pushed_max_offset   = offset;
                        break;
                    }
                }
            }

            auto sectors_count = (pushed_max_offset - start_offset) / sector_size;
            auto start_sector  = start_offset / sector_size;

            cmd.sector       = start_sector + sector_start;
            cmd.sector_count = sectors_count;

            auto result = co_await cmd.execute(0x25, 30'000);
            if (result != Command::Result::Success) {
                co_return std::unexpected(-EIO);
            }

            bytes_read = pushed_max_offset;
        }

        co_return std::move(object);
    } catch (const std::system_error &e) {
        printf("Error reading disk: %s\n", e.what());
        co_return std::unexpected(-EIO);
    }
}

pmos::async::detached_task publish_disk(AHCIPort &port, uint64_t sector_count,
                                         size_t logical_sector_size, size_t physical_sector_size)
{
    struct pmos::DiskInfo info;
    info.sector_count = sector_count;
    info.logical_sector_size = logical_sector_size;
    info.physical_sector_size = physical_sector_size;
    info.name = "system.disk." + pci_string + "_port" + std::to_string(port.index);

    struct AHCIIo: pmos::IoOps {
        size_t logical_sector_size;
        AHCIPort &port;
        AHCIIo(AHCIPort &port): port(port) {}
        AHCIIo(AHCIPort &port, size_t logical_sector_size): logical_sector_size(logical_sector_size), port(port) {}

        pmos::async::task<std::expected<pmos::Right, int>> read(uint64_t logical_sector_start, uint64_t sector_count) override {
            return handle_disk_read(port, logical_sector_start, sector_count, logical_sector_size);
        }
    };

    auto io_ops = new AHCIIo(port, logical_sector_size);
    if (!io_ops) {
        printf("Failed to allocate AHCIIo for port %i\n", port.index);
        co_return;
    }

    auto disk_handler = pmos::DiskHandler::create(*io_ops, std::move(info), dispatcher, pmbus_helper);
    if (!disk_handler) {
        printf("Failed to create disk handler for port %i\n", port.index);
        co_return;
    }
}
