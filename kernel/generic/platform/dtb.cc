#include "dtb.hh"

#include <inttypes.h>
#include <kern_logger/kern_logger.hh>
#include <smoldtb.h>
#include <memory/malloc.hh>

using namespace kernel;

klib::shared_ptr<paging::Mem_Object> dtb_object = nullptr;

// Reads big-endian 32 bit uint into native endianness
static u32 be32(u32 input)
{
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    return input;
#else
    u32 temp = 0;
    temp |= (input & 0xFF) << 24;
    temp |= (input & 0xFF00) << 8;
    temp |= (input & 0xFF0000) >> 8;
    temp |= (input & 0xFF000000) >> 24;
    return temp;
#endif
}

void *dtb_virt_base = nullptr;

void init_dtb(phys_addr_t phys_addr)
{
    fdt_header h;
    copy_from_phys(phys_addr, &h, sizeof(h));

    if (be32(h.magic) != FDT_MAGIC) {
        log::serial_logger.printf("Error: invalid FDT magic, got %" PRIx32 "\n", h.magic);
        return;
    }

    const size_t page_mask = PAGE_SIZE - 1;
    u32 total_size = be32(h.totalsize);
    // Align up to the nearest page
    total_size     = (total_size + page_mask) & ~page_mask;

    log::serial_logger.printf("FDT at 0x%" PRIx64 ", size 0x%" PRIx32 "\n",
                              static_cast<u64>(phys_addr), total_size);

    // FDT should be reclaimable
    dtb_object =
        paging::Mem_Object::create_from_phys(phys_addr, total_size, true, paging::Mem_Object::Protection::Readable);
    if (not dtb_object) {
        log::serial_logger.printf("Error: could not create FDT object\n");
        return;
    }

    // Map it into the kernel space
    const paging::Page_Table_Arguments args = {
        .readable           = true,
        .writeable          = false,
        .user_access        = false,
        .global             = false,
        .execution_disabled = true,
        .extra              = 0,
        .cache_policy       = paging::Memory_Type::Normal,
    };
    auto t = dtb_object->map_to_kernel(0, total_size, args);
    assert(t.success());
    void *const virt_base = t.val;
    if (virt_base == nullptr) {
        log::serial_logger.printf("Error: could not map FDT object\n");
        return;
    }
    ::dtb_virt_base = virt_base;

    log::serial_logger.printf("FDT mapped to %p\n", virt_base);

    dtb_ops ops = {.malloc = malloc,
                   .free =
                       [](void *ptr, size_t size) {
                           (void)size;
                           free(ptr);
                       },
                   .on_error = [](const char *why) { log::serial_logger.printf("Error: %s\n", why); }};

    dtb_init(reinterpret_cast<uintptr_t>(virt_base), ops);

    log::serial_logger.printf("FDT initialized!\n");
}

bool have_dtb() { return dtb_virt_base != nullptr; }