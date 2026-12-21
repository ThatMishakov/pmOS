#pragma once
#include <pmos/async/coroutines.hh>
#include "helpers.hh"
#include <expected>
#include <cstdint>
#include "pmbus_helper.hh"

namespace pmos
{

class IoOps
{
public:
    virtual inline pmos::async::task<std::expected<pmos::Right, int>> read(uint64_t logical_sector_start, uint64_t sector_count)
    {
        (void)logical_sector_start;
        (void)sector_count;
        co_return std::unexpected(-ENOSYS);
    }

    virtual ~IoOps() = default;
};

struct DiskInfo
{
    unsigned physical_sector_size;
    unsigned logical_sector_size;
    uint64_t sector_count;
    std::string name;

    pmos::ipc::BUSObject extra_properties;
};

class DiskHandler
{
public:
    static DiskHandler *create(IoOps &io_ops, DiskInfo info, PortDispatcher &dispatcher, pmos::PMBUSHelper &helper);

    const DiskInfo &info() const { return info_; }
    IoOps &io_ops() { return io_ops_; }
    PortDispatcher &dispatcher() { return dispatcher_; }
    PMBUSHelper &pmbus_helper() { return helper_; }

private:
    DiskHandler(IoOps &io_ops, DiskInfo info, PortDispatcher &dispatcher, PMBUSHelper &helper) : io_ops_(io_ops), info_(info), dispatcher_(dispatcher), helper_(helper) {}

    IoOps &io_ops_;
    PortDispatcher &dispatcher_;
    DiskInfo info_;
    PMBUSHelper &helper_;
};


} // namespace pmos
