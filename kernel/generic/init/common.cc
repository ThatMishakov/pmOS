#include <inttypes.h>
#include <types.hh>
#include <kern_logger/kern_logger.hh>
#include <messaging/rights.hh>
#include "common.hh"
#include <flanterm.h>
#include <flanterm_backends/fb.h>
#include <memory/vmm.hh>
#include <memory/paging.hh>
#include <pmos/utility/scope_guard.hh>
#include <platform/platform.hh>

using namespace kernel;
using namespace kernel::log;
using namespace kernel::paging;

#if defined(ENABLE_ACPI)
#include <uacpi/uacpi.h>
#include <uacpi/kernel_api.h>

phys_addr_t rsdp = -1ULL;
uacpi_status uacpi_kernel_get_rsdp(uacpi_phys_addr *out_rsdp_address)
{
    if (rsdp == RSDP_INITIALIZER)
        return UACPI_STATUS_NOT_FOUND;

    *out_rsdp_address = rsdp;
    return UACPI_STATUS_OK;
}

size_t uacpi_early_size = 0x1000;
char *uacpi_temp_buffer = nullptr;

void init_acpi(phys_addr_t rsdp_addr)
{
    if (rsdp_addr == 0) {
        serial_logger.printf("Warning: ACPI RSDP addr is 0...");
        return;
    }

    rsdp = rsdp_addr;

    for (;;) {
        uacpi_temp_buffer = new char[uacpi_early_size];
        if (!uacpi_temp_buffer)
            panic("Couldn't allocate memory for uACPI early buffer");
    
        auto ret = uacpi_setup_early_table_access((void *)uacpi_temp_buffer, uacpi_early_size);
        if (ret == UACPI_STATUS_OK)
        break;

        delete uacpi_temp_buffer;
        if (ret == UACPI_STATUS_OUT_OF_MEMORY) {
            uacpi_early_size += 4096;
        } else {
            serial_logger.printf("uacpi_initialize error: %s", uacpi_status_to_string(ret));
            return;
        }
    }
}


klib::unique_ptr<load_tag_generic> construct_load_tag_rsdp()
{
    if (rsdp == RSDP_INITIALIZER)
        return {};

    klib::unique_ptr<load_tag_generic> tag = (load_tag_generic *)new load_tag_rsdp;

    auto *t   = (load_tag_rsdp *)tag.get();
    t->header = LOAD_TAG_RSDP_HEADER;
    t->rsdp   = rsdp;

    return tag;
}
#else
klib::unique_ptr<load_tag_generic> construct_load_tag_rsdp()
{
    return {};
}
#endif

pmos::containers::vector<boot_module> modules;

klib::unique_ptr<load_tag_generic> construct_load_tag_for_modules(kernel::proc::TaskGroup *group)
{
    assert(group);

    // Calculate the size
    u64 size = 0;

    // Header
    size += sizeof(load_tag_load_modules_descriptor);

    // module_descriptor tags
    size += sizeof(module_descriptor) * modules.size();
    u64 string_offset = size;

    // Strings
    for (const auto &t: modules) {
        size += t.path.size() + 1;
        size += t.cmdline.size() + 1;
    }

    // Align to u64
    size = (size + 7) & ~7UL;

    // Allocate the tag
    // I think this is undefined behavior, but who cares :)
    klib::unique_ptr<load_tag_generic> tag = (load_tag_generic *)new u64[size / 8];
    if (!tag) {
        panic("Failed to allocate memory for load tag");
        return nullptr;
    }

    tag->tag            = LOAD_TAG_LOAD_MODULES;
    tag->flags          = 0;
    tag->offset_to_next = size;

    load_tag_load_modules_descriptor *desc = (load_tag_load_modules_descriptor *)tag.get();

    desc->modules_count = modules.size();

    serial_logger.printf("Constructing load tag for %" PRIu64 " modules\n", desc->modules_count);
    // Fill in the tags
    for (size_t i = 0; i < modules.size(); i++) {
        auto &mod         = modules[i];
        auto &descriptor = desc->modules[i];

        auto result = kernel::ipc::MemObjectRight::create_for_group(mod.object, group);
        if (!result)
            panic("Failed to create right for the memory object during task 1 init!");

        serial_logger.printf("Module: %s, cmdline: %s\n", modules[i].path.c_str(), modules[i].cmdline.c_str());

        descriptor.memory_object_id = result.val->right_sender_id;
        descriptor.size             = mod.size;
        memcpy((char *)tag.get() + string_offset, mod.path.c_str(), mod.path.size() + 1);
        descriptor.path_offset = string_offset;
        string_offset += mod.path.size() + 1;
        memcpy((char *)tag.get() + string_offset, mod.cmdline.c_str(),
               mod.cmdline.size() + 1);
        descriptor.cmdline_offset = string_offset;
        string_offset += mod.cmdline.size() + 1;
    }

    return tag;
}

char *strnchr(const char *s, size_t len, int c)
{
    for (size_t i = 0; i < len; ++i) {
        if (s[i] == c)
            return (char *)(s + i);
    }

    return nullptr;
}

klib::string module_path(char *name, size_t max_len)
{
    auto separator = strnchr(name, max_len, ';');
    if (!separator)
        return klib::string(name, max_len);

    return klib::string(name, separator - name);
}
klib::string module_cmdline(char *name, size_t max_len)
{
    auto separator = strnchr(name, max_len, ';');
    if (!separator)
        return "";

    return klib::string(separator + 1, max_len - (separator - name) - 1);
}

extern "C" {
void *malloc(size_t size);
void free(void *ptr);
}

flanterm_context *ft_ctx = nullptr;
uint32_t *fb_virt        = nullptr;

// TODO: Enable this with cmdline
bool use_kernel_fb = false;

void init_kernel_fb(phys_addr_t fb_phys, unsigned width, unsigned height, unsigned pitch, unsigned bpp, unsigned red_mask, unsigned red_shift, unsigned green_mask, unsigned green_shift, unsigned blue_mask, unsigned blue_shift, unsigned memory_model)
{
    if (!use_kernel_fb)
        return;

    if (memory_model != 1) {
        serial_logger.printf("Unsupported framebuffer memory model: %u\n", memory_model);
        return;
    }

    const phys_addr_t page_mask = PAGE_SIZE - 1;

    size_t fb_size   = pitch * height;
    size_t fb_offset = size_t(fb_phys) & page_mask;
    fb_size          = (fb_size + fb_offset + page_mask) & ~page_mask;
    fb_virt          = (uint32_t *)vmm::kernel_space_allocator.virtmem_alloc(fb_size / PAGE_SIZE);
    if (!fb_virt)
        return;

    paging::Page_Table_Arguments args = {
        .readable           = true,
        .writeable          = true,
        .user_access        = false,
        .global             = true,
        .execution_disabled = true,
        .extra              = 0,
        .cache_policy       = paging::Memory_Type::Framebuffer,
    };

    uint64_t phys_addr_all = (uint64_t)fb_phys - fb_offset;
    auto result =
        map_kernel_pages(phys_addr_all, fb_virt, fb_size, args);
    if (result != 0) {
        serial_logger.printf("Failed to map framebuffer\n");
        vmm::kernel_space_allocator.virtmem_free((void *)fb_virt, fb_size / PAGE_SIZE);
        return;
    }

    fb_virt = (uint32_t *)((char *)fb_virt + fb_offset);

    ft_ctx = flanterm_fb_init(
        malloc, [](void *ptr, size_t) { free(ptr); }, fb_virt, width, height,
        pitch, red_mask, red_shift, green_mask, green_shift,
        blue_mask, blue_shift, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
        0, 0, 1, 0, 0, 0, 0, true);
}

struct manifest_entry {
    std::string_view path;
    std::string_view name;
};

static std::string_view trim_ws(std::string_view sv)
{
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r'))
        sv.remove_prefix(1);
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r'))
        sv.remove_suffix(1);
    return sv;
}

static std::string_view next_line(std::string_view &text)
{
    auto nl = text.find('\n');
    if (nl == std::string_view::npos) {
        auto line = text;
        text = {};
        return line;
    }
    std::string_view line(text.data(), nl);
    text.remove_prefix(nl + 1);
    return line;
}

static std::string_view unquote(std::string_view sv)
{
    if (sv.size() >= 2 && sv.front() == '"' && sv.back() == '"') {
        sv.remove_prefix(1);
        sv.remove_suffix(1);
    }
    return sv;
}

template <typename F>
static void parse_manifest(std::span<const char> data, F &&on_entry)
{
    std::string_view text(data.data(), data.size());
    manifest_entry cur{};
    bool in_module = false;

    auto flush = [&]() {
        if (in_module && !cur.path.empty() && !cur.name.empty())
            on_entry(cur);
        cur = {};
    };

    while (!text.empty()) {
        auto line = trim_ws(next_line(text));
        if (line.empty() || line.front() == '#')
            continue;

        if (line.front() == '[' && line.back() == ']') {
            flush();
            in_module = (line == "[module]");
            continue;
        }

        if (!in_module)
            continue;

        auto eq = line.find('=');
        if (eq == std::string_view::npos)
            continue;

        auto key = trim_ws({line.data(), eq});
        auto val = unquote(trim_ws({line.data() + eq + 1, line.size() - eq - 1}));

        if (key == "path")
            cur.path = val;
        else if (key == "name")
            cur.name = val;
    }

    flush();
}

struct cpio_header {
    char c_magic[6];
    char c_ino[8];
    char c_mode[8];
    char c_uid[8];
    char c_gid[8];
    char c_nlink[8];
    char c_mtime[8];
    char c_filesize[8];
    char c_devmajor[8];
    char c_devminor[8];
    char c_rdevmajor[8];
    char c_rdevminor[8];
    char c_namesize[8];
    char c_check[8];
};
constexpr size_t cpio_header_size = 110;
static_assert(sizeof(cpio_header) == cpio_header_size, "cpio_header size is not 110 bytes");

// Latest GCC/libstdc++ doesn't implement freestanding charconv, cool
static bool parse_cpio_hex(const char (&field)[8], uint64_t &out)
{
    uint64_t val = 0;
    for (char c : field) {
        uint64_t digit;
        if (c >= '0' && c <= '9') {
            digit = c - '0';
        } else if (c >= 'a' && c <= 'f') {
            digit = c - 'a' + 10;
        } else if (c >= 'A' && c <= 'F') {
            digit = c - 'A' + 10;
        } else {
            return false;
        }
        val = (val << 4) | digit;
    }
    out = val;
    return true;
}

// Avoid inird inside of initrd stuff...
pmos::containers::vector<boot_module> initrd_modules;

static void parse_initrd_module(const void *ptr, size_t size)
{
    pmos::containers::map<std::string_view, std::span<const char>> files;

    while (size >= cpio_header_size) {
        cpio_header *header = (cpio_header *)ptr;
        if (memcmp(header->c_magic, "070701", 6) != 0 && memcmp(header->c_magic, "070702", 6) != 0) {
            serial_logger.printf("Invalid cpio magic: %.*s\n", 6, header->c_magic);
            return;
        }

        uint64_t filesize = 0;
        if (!parse_cpio_hex(header->c_filesize, filesize)) {
            serial_logger.printf("Failed to parse c_filesize: %.*s\n", 8, header->c_filesize);
            return;
        }

        uint64_t namesize = 0;
        if (!parse_cpio_hex(header->c_namesize, namesize)) {
            serial_logger.printf("Failed to parse c_namesize: %.*s\n", 8, header->c_namesize);
            return;
        }

        uint64_t mode = 0;
        if (!parse_cpio_hex(header->c_mode, mode)) {
            serial_logger.printf("Failed to parse c_mode: %.*s\n", 8, header->c_mode);
            return;
        }

        if (namesize == 0 || namesize > size - cpio_header_size) {
            serial_logger.printf("Invalid c_namesize: %.*s\n", 8, header->c_namesize);
            return;
        }
        const char *name = (const char *)ptr + cpio_header_size;
        if (strcmp(name, "TRAILER!!!") == 0) {
            // end of the archive
            break;
        }

        uint64_t data_offset = cpio_header_size + namesize;
        data_offset = (data_offset + 3) & ~3UL;
        uint64_t data_end = data_offset + filesize;
        data_end = (data_end + 3) & ~3UL;

        if (data_end > size) {
            serial_logger.printf("CPIO entry exceeds archive size\n");
            return;
        }

        auto p = static_cast<const char *>(ptr);

        ptr = (char *)ptr + data_end;
        size -= data_end;

        size_t name_len = (name[namesize - 1] == '\0') ? namesize - 1 : namesize;
        std::string_view sv(name, name_len);
        
        // serial_logger.printf("CPIO file: %.*s, size: %" PRIu64 " mode: %" PRIu64 "\n", (int)sv.size(), sv.data(), filesize, mode);

        if ((mode & 0170000) == 0100000) { // regular file
            if (sv.starts_with("boot/"))
                sv.remove_prefix(4); // "boot/foo" -> "/foo"
            auto [it, _] = files.insert_noexcept({sv, std::span<const char>(p + data_offset, filesize)});
            if (it == files.end())
                panic("Failed to insert file into files map");
        }
    }

    auto manifest_it = files.find("/manifest.txt");
    if (manifest_it == files.end()) {
        serial_logger.printf("No /manifest.txt found in initrd\n");
        return;
    }

    auto &manifest = manifest_it->second;
    parse_manifest(manifest, [&](const manifest_entry &entry) {
        auto file_it = files.find(entry.path);
        if (file_it == files.end()) {
            serial_logger.printf("Manifest entry %.*s not found in initrd\n", (int)entry.path.size(), entry.path.data());
            return;
        }

        auto &file_data = file_it->second;

        size_t size_pages = (file_data.size() + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
        auto object = Mem_Object::create(size_pages / PAGE_SIZE);

        if (!object) {
            serial_logger.printf("Failed to create memory object for module %.*s\n", (int)entry.name.size(), entry.name.data());
            return;
        }

        // Map the file data into the memory object
        auto result = object->map_to_kernel(0, size_pages, {
            .readable           = true,
            .writeable          = true,
            .user_access        = false,
            .global             = false,
            .execution_disabled = true,
            .extra              = 0,
            .cache_policy       = paging::Memory_Type::Normal,
        });
        if (!result.success()) {
            serial_logger.printf("Failed to map module %.*s into kernel space\n", (int)entry.name.size(), entry.name.data());
            return;
        }

        memcpy(result.val, file_data.data(), file_data.size());

        auto ctx = TLBShootdownContext::create_kernel();
        unmap_kernel_pages(ctx, result.val, size_pages, false);

        auto path = klib::string(entry.path.data(), entry.path.size());
        auto name = klib::string(entry.name.data(), entry.name.size());

        boot_module m = {
            .path      = std::move(path),
            .cmdline   = std::move(name),
            .phys_addr = 0,
            .size      = file_data.size(),
            .object    = std::move(object),
        };

        initrd_modules.push_back(std::move(m));
    });
}

void init_initrd()
{
    const klib::string initrd_cmdline = "initrd";

    auto it = modules.begin();
    while (it != modules.end()) {
        auto &m = *it;
        if (m.cmdline != initrd_cmdline) {
            ++it;
            continue;
        }

        if (m.size < cpio_header_size) {
            serial_logger.printf("Initrd module is too small to be a valid cpio archive\n");
            it = modules.erase(it);
            continue;
        }

        const size_t page_mask = PAGE_SIZE - 1;
        auto size_pages = (m.size + page_mask) & ~page_mask;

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
        auto t = m.object->map_to_kernel(0, size_pages, args);
        if (!t.success())
            panic("Failed to map initrd into kernel space");
        pmos::utility::scope_guard unmap_guard([&]() {
            auto ctx = TLBShootdownContext::create_kernel();
            (void)unmap_kernel_pages(ctx, t.val, size_pages, false);
        });

        parse_initrd_module(t.val, m.size);
        
        it = modules.erase(it);
    }

    auto result = modules.reserve(modules.size() + initrd_modules.size());
    if (!result)
        panic("Failed to reserve space for initrd modules");

    while (!initrd_modules.empty()) {
        modules.push_back(std::move(initrd_modules.back()));
        initrd_modules.pop_back();
    }

    initrd_modules = {};
}

klib::unique_ptr<load_tag_generic> construct_load_tag_platform(proc::TaskGroup *group)
{
    assert(group);
    auto right = platform::PlatformRight::create_for_group(group);
    if (!right)
        panic("Failed to create platform right for task 1");

    klib::unique_ptr<load_tag_generic> tag = (load_tag_generic *)new load_tag_platform;
    if (!tag)
        panic("Failed to allocate memory for platform load tag");

    auto t               = (load_tag_platform *)tag.get();
    t->header            = LOAD_TAG_PLATFORM_HEADER;
    t->platform_right_id = right.val->right_sender_id;

    return tag;
}
