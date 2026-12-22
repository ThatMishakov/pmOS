#include <pmos/disk_handler.hh>
#include <pmos/ipc/bus_object.hh>
#include <cstdlib>
#include <iostream>
#include <cstring>

namespace {

bool handle_create_right(pmos::Right disk_right, int result, pmos::Right &reply_right)
{
    IPC_Disk_Create_Right_Reply reply = {
        .type = IPC_Disk_Create_Right_Reply_NUM,
        .flags = 0,
        .result_code = static_cast<int16_t>(result),
    };

    auto r = send_message_right_one(reply_right, reply, {}, true, std::move(disk_right));
    if (!r) {
        printf("Failed to send disk create right reply: %i (%s)\n", (int)r.error().first, strerror(r.error().first));
        return false;
    }
    return true;
}

void handle_create_right_error(int result, pmos::Right &reply_right)
{
    handle_create_right({}, result, reply_right);
}

pmos::async::detached_task handle_ipc(pmos::DiskHandler *disk_handler, pmos::ReceiveRight port_right, uint64_t from_sector, uint64_t to_sector_count);
void handle_right_create(pmos::DiskHandler *disk_handler, IPC_Disk_Create_Right request, uint64_t from_sector, uint64_t to_sector_count, pmos::Right reply_right)
{
    if (request.sector_count == 0) {
        handle_create_right_error(-EINVAL, reply_right);
        return;
    }

    auto req_start = request.start_sector;
    auto req_count = request.sector_count;

    if (req_start > UINT64_MAX - req_count || req_start + req_count > to_sector_count) {
        handle_create_right_error(-E2BIG, reply_right);
        return;
    }

    if (from_sector > UINT64_MAX - req_start) {
        handle_create_right_error(-E2BIG, reply_right);
        return;
    }

    auto sector_start = req_start + from_sector;
    auto sector_count = req_count;

    if (from_sector > UINT64_MAX - to_sector_count) {
        handle_create_right_error(-E2BIG, reply_right);
        return;
    }

    auto constraint_end = from_sector + to_sector_count;

    if (sector_start > UINT64_MAX - sector_count || sector_start + sector_count > constraint_end) {
        handle_create_right_error(-E2BIG, reply_right);
        return;
    }

    auto e = disk_handler->dispatcher().get_port().create_right(pmos::RightType::SendMany);
    if (not e) {
        handle_create_right_error(-ENOMEM, reply_right);
        return;
    }

    handle_ipc(disk_handler, std::move(e->second), sector_start, sector_count);
    handle_create_right(std::move(e->first), 0, reply_right);
}

void handle_disk_describe(const pmos::DiskHandler *disk_handler, uint64_t to_sector_count, pmos::Right reply_right)
{
    const auto &info = disk_handler->info();

    IPC_Disk_Describe_Reply reply = {
        .type = IPC_Disk_Describe_Reply_NUM,
        .flags = 0,
        .result_code = 0,
        .sector_count = to_sector_count,
        .logical_sector_size = info.logical_sector_size,
        .physical_sector_size = info.physical_sector_size,
    };

    auto r = send_message_right_one(reply_right, reply, {}, true);
    if (!r) {
        printf("Failed to send disk describe reply: %i (%s)\n", (int)r.error().first, strerror(r.error().first));
    }
}

void handle_disk_read(pmos::Right memory_object, int result, pmos::Right &reply_right)
{
    // TODO: Memory object handling
    IPC_Disk_Read_Reply reply = {
        .type        = IPC_Disk_Read_Reply_NUM,
        .flags       = 0,
        .result_code = static_cast<int16_t>(result),
    };

    // printf("Sending reply to disk read status %i\n", result);
    auto r = send_message_right_one(reply_right, reply, {}, true, std::move(memory_object));
    if (!r) {
        printf("Failed to send disk read reply: %i (%s)\n", (int)r.error().first, strerror(r.error().first));
    }
}

void handle_disk_read_error(int result, pmos::Right &reply_right)
{
    handle_disk_read({}, result, reply_right);
}

pmos::async::detached_task publish_disk(pmos::DiskHandler *disk_handler, pmos::Right right)
{
    const auto &info = disk_handler->info();

    pmos::ipc::BUSObject object;
    object.set_name(info.name);
    object.set_property("device", "hard_disk");
    object.set_property("sector_count", info.sector_count);
    object.set_property("logical_sector_size", info.logical_sector_size);
    object.set_property("physical_sector_size", info.physical_sector_size);
    // object.set_property("namespace_id", ns->id);

    std::cout << "pmoscxx: Publishing disk " << info.name << "\n";

    co_await disk_handler->pmbus_helper().publish_object(std::move(object), std::move(right));
}

pmos::async::detached_task handle_disk_read(pmos::DiskHandler *disk_handler, IPC_Disk_Read request, uint64_t from_sector, uint64_t to_sector_count, pmos::Right reply_right)
{
    if (request.sector_count == 0) {
        handle_disk_read_error(-EINVAL, reply_right);
        co_return;
    }

    auto req_start = request.start_sector;
    auto req_count = request.sector_count;

    if (req_start > UINT64_MAX - req_count || req_start + req_count > to_sector_count) {
        handle_disk_read_error(-E2BIG, reply_right);
        co_return;
    }

    if (from_sector > UINT64_MAX - req_start) {
        handle_disk_read_error(-E2BIG, reply_right);
        co_return;
    }

    auto sector_start = req_start + from_sector;
    auto sector_count = req_count;

    if (from_sector > UINT64_MAX - to_sector_count) {
        handle_disk_read_error(-E2BIG, reply_right);
        co_return;
    }

    auto constraint_end = from_sector + to_sector_count;

    if (sector_start > UINT64_MAX - sector_count || sector_start + sector_count > constraint_end) {
        handle_disk_read_error(-E2BIG, reply_right);
        co_return;
    }

    auto result = co_await disk_handler->io_ops().read(sector_start, sector_count);
    if (!result) {
        handle_disk_read_error(result.error(), reply_right);
        co_return;
    } else {
        handle_disk_read(std::move(result.value()), 0, reply_right);
        co_return;
    }
}

pmos::async::detached_task handle_ipc(pmos::DiskHandler *disk_handler, pmos::ReceiveRight receive_right, uint64_t from_sector, uint64_t to_sector_count)
{
    while (true) {
        auto msg = co_await disk_handler->dispatcher().get_message(receive_right);
        if (!msg) {
            fprintf(stderr, "pmoscxx: Failed to get message for port! %i\n", msg.error());
            exit(1);
        }

        if (msg->data.size() < sizeof(IPC_Generic_Msg)) {
            fprintf(stderr, "pmoscxx: Received message too small for header! Ignoring.\n");
            continue;
        }

        auto header = reinterpret_cast<const IPC_Generic_Msg *>(msg->data.data());
        switch (header->type) {
        case IPC_Kernel_Receive_Right_Destroyed_NUM:
            break;
        case IPC_Disk_Create_Right_NUM: {
            if (msg->data.size() < sizeof(IPC_Disk_Create_Right)) {
                fprintf(stderr, "pmoscxx: Received message IPC_Disk_Create_Right with too small of size\n");
                break;
            }

            auto cmsg = (IPC_Disk_Create_Right *)msg->data.data();

            handle_right_create(disk_handler, *cmsg, from_sector, to_sector_count, std::move(msg->reply_right));
        } break;
        case IPC_Disk_Describe_NUM: {
            if (msg->data.size() < sizeof(IPC_Disk_Describe)) {
                fprintf(stderr, "pmoscxx: Received message IPC_Disk_Describe with too small of size\n");
                break;
            }

            handle_disk_describe(disk_handler, to_sector_count, std::move(msg->reply_right));
        } break;
        case IPC_Disk_Read_NUM: {
            if (msg->data.size() < sizeof(IPC_Disk_Read)) {
                fprintf(stderr, "pmoscxx: Received message IPC_Disk_Read with too small of size\n");
                break;
            }

            auto rmsg = (IPC_Disk_Read *)msg->data.data();

            handle_disk_read(disk_handler, *rmsg, from_sector, to_sector_count, std::move(msg->reply_right));
        } break;
        default:
            fprintf(stderr, "NVMe: Received message with unknown type %u! Ignoring.\n", header->type);
            break;
        }
    }
}

} // namespace

namespace pmos
{

DiskHandler *DiskHandler::create(IoOps &io_ops, DiskInfo info, PortDispatcher &dispatcher, pmos::PMBUSHelper &helper)
{
    auto disk_handler = new DiskHandler(io_ops, std::move(info), dispatcher, helper);

    auto [r, port_right] = disk_handler->dispatcher().get_port().create_right(pmos::RightType::SendMany).value();
    handle_ipc(disk_handler, std::move(port_right), 0, info.sector_count);
    publish_disk(disk_handler, std::move(r));

    return disk_handler;
}

} // namespace pmos
