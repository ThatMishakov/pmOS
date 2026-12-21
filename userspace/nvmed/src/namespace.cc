#include "namespace.hh"
#include "common.hh"
#include "queue.hh"
#include "spec.hh"
#include <iostream>
#include <pmos/device_handler.hh>
#include <unistd.h>
#include <pmos/utility/scope_guard.hh>
#include <pmos/memory.h>
#include <sys/mman.h>
#include <memory>
#include <pmos/helpers.hh>
#include <pmos/pmbus_helper.hh>
#include <cstring>
#include <pmos/disk_handler.hh>

extern pmos::PortDispatcher dispatcher;
extern pmos::PMBUSHelper pmbus_helper;

extern std::string serial_number;

uint64_t align_to_page(uint64_t size) { 
    uint64_t page_size = getpagesize();
    return (size + page_size - 1) & ~(page_size - 1);
}

pmos::async::task<std::expected<pmos::Right, int>> read_namespace(std::shared_ptr<NVMeNamespace> ns, uint64_t sector_start, uint64_t sector_count)
{
    const uint64_t page_size = getpagesize();
    const uint64_t page_mask = page_size - 1;
    const uint64_t total_bytes = sector_count * ns->block_size;
    const uint64_t size_aligned = (total_bytes + page_mask) & ~page_mask;
    const uint64_t pages_count = size_aligned / getpagesize();

    uint64_t list_pages = 0;
    const uint64_t data_pages = pages_count;
    if (data_pages > 2) {
        const uint64_t entries_per_page = page_size / sizeof(uint64_t);
        const uint64_t data_entries = data_pages - 1;

        // k list pages hold k * (entries_per_page - 1) + 1 data entries.
        list_pages = 1 + (data_entries - 2) / (entries_per_page - 1);
    }

    void *region_addr = nullptr;
    if (list_pages > 0) {
        auto region = create_normal_region(0, nullptr, list_pages * page_size, PROT_READ | PROT_WRITE | CREATE_FLAG_DMA | CREATE_FLAG_ALLOW_DISCONTINUOUS);
        if ((long)region.result < 0)
            co_return std::unexpected(-ENOMEM);

        region_addr = region.virt_addr;
    }
    pmos::utility::scope_guard cleanup_region([region_addr, list_pages, page_size]() {
        if (region_addr) {
            munmap(region_addr, list_pages * page_size);
        }
    });

    auto res = pmos::create_mem_object_noexcept(size_aligned, CREATE_FLAG_DMA | CREATE_FLAG_ALLOW_DISCONTINUOUS);
    if (!res)
        co_return std::unexpected(res.error());
    auto object = std::move(res.value());

    NVMeCommand cmd = {};
    cmd.opcode = 0x02; // Read
    cmd.command_id = 1;
    cmd.nsid = ns->id;
    cmd.cdw10 = sector_start & 0xFFFFFFFF;
    cmd.cdw11 = (sector_start >> 32) & 0xFFFFFFFF;
    cmd.cdw12 = sector_count - 1;

    auto first = get_page_phys_address_from_object(
        object.get(), 0, 0);
    if (first.result != SUCCESS) {
        co_return std::unexpected(first.result);
    }
    cmd.prp1 = first.phys_addr;

    if (pages_count == 2) {
        // PRP2 points directly to the second data page.
        auto second = get_page_phys_address_from_object(
            object.get(), page_size, 0);
        if (second.result != SUCCESS) {
            co_return std::unexpected(second.result);
        }
        cmd.prp2 = second.phys_addr;
    } else if (pages_count > 2) {
        auto *entries = static_cast<uint64_t *>(region_addr);
        const uint64_t entries_per_page = page_size / sizeof(uint64_t);

        auto first_list = get_page_phys_address(0, region_addr, 0);
        if (first_list.result != SUCCESS) {
            co_return std::unexpected(first_list.result);
        }
        cmd.prp2 = first_list.phys_addr;

        uint64_t data_page = 1; // Page 0 is already covered by PRP1.

        for (uint64_t list_page = 0; list_page < list_pages; ++list_page) {
            auto *list = entries + list_page * entries_per_page;
            const bool has_next = list_page + 1 < list_pages;
            const uint64_t slots = entries_per_page - (has_next ? 1 : 0);

            for (uint64_t slot = 0; slot < slots && data_page < pages_count; ++slot, ++data_page) {
                auto page = get_page_phys_address_from_object(
                    object.get(), data_page * page_size, 0);
                if (page.result != SUCCESS) {
                    co_return std::unexpected(page.result);
                }
                list[slot] = page.phys_addr;
            }

            if (has_next) {
                auto *next_list = entries + (list_page + 1) * entries_per_page;
                auto next = get_page_phys_address(0, next_list, 0);
                if (next.result != SUCCESS) {
                    co_return std::unexpected(next.result);
                }
                list[entries_per_page - 1] = next.phys_addr;
            }
        }
    }

    dma_wmb();

    auto result = co_await data_submission_queue->submit_command(cmd);
    if (!result.success()) {
        co_return std::unexpected(-EIO);
    }

    dma_rmb();

    co_return std::move(object);
}

pmos::async::detached_task handle_namespace(uint32_t namespace_id)
{
    std::cout << "Identifying namespace " << namespace_id << "...\n";

    auto page_size = getpagesize();
    auto region = create_normal_region(0, nullptr, page_size, PROT_READ | PROT_WRITE | CREATE_FLAG_DMA);
    if ((long)region.result < 0) {
        std::cout << "Failed to allocate memory for NVMe identify controller data: " << (int)region.result << " (" << strerror(-region.result) << ")\n";
        exit(1);
    }
    pmos::utility::scope_guard cleanup_region([region, page_size]() {
        munmap(region.virt_addr, page_size);
    });

    auto phys_addr = get_page_phys_address(0, region.virt_addr, 0);
    if ((long)phys_addr.result < 0) {
        std::cout << "Could not get physical address for NVMe identify controller data: "
                    << (int)phys_addr.result << " (" << strerror(-phys_addr.result) << ")\n";
        exit(1);
    }

    NVMeCommand cmd = {};
    cmd.opcode = 0x06; // Identify
    cmd.command_id = 1;
    cmd.nsid = namespace_id;
    cmd.prp1 = phys_addr.phys_addr;
    cmd.cdw10 = 0; // Identify namespace

    dma_wmb();

    auto completion_entry = co_await admin_submission_queue->submit_command(cmd);
    if (!completion_entry.success()) {
        std::cout << "Identify controller command failed with status: " << completion_entry.status << "\n";
        exit(1);
    }

    dma_rmb();

    auto *ns = reinterpret_cast<IdentifyNamespace *>(region.virt_addr);
    auto flbas = ns->flbas & 0xf;
    auto lbaf = ns->lbaf[flbas];
    unsigned block_size = 1u << lbaf.ds;
    auto size = ns->nsze;

    std::cout << "Namespace " << namespace_id << ": size (blocks) = " << size << ", block size = " << block_size << "\n";

    auto ns_ptr = std::make_shared<NVMeNamespace>();
    ns_ptr->id = namespace_id;
    ns_ptr->size = size;
    ns_ptr->block_size = block_size;

    struct NvmeIo: pmos::IoOps {
        std::shared_ptr<NVMeNamespace> ns;
        NvmeIo(std::shared_ptr<NVMeNamespace> ns): ns(ns) {}

        pmos::async::task<std::expected<pmos::Right, int>> read(uint64_t sector_start, uint64_t sector_count) override {
            return read_namespace(ns, sector_start, sector_count);
        }
    };

    auto io_ops = new NvmeIo(ns_ptr);
    if (!io_ops) {
        std::cout << "Failed to allocate NVMe IO operations\n";
        exit(1);
    }

    pmos::DiskInfo info;
    info.physical_sector_size = block_size;
    info.logical_sector_size = block_size;
    info.sector_count = size;
    info.name = "system.disk." + serial_number + "_ns" + std::to_string(namespace_id);
    auto disk_handler = pmos::DiskHandler::create(*io_ops, std::move(info), dispatcher, pmbus_helper);
    if (!disk_handler) {
        std::cout << "Failed to create NVMe disk handler\n";
        exit(1);
    }
}
