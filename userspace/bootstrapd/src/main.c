/* Copyright (c) 2024, Mikhail Kovalev
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice, this
 *    list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 *
 * 3. Neither the name of the copyright holder nor the names of its
 *    contributors may be used to endorse or promote products derived from
 *    this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
 * CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "fs.h"
#include "init/init.h"
#include "io.h"
#include "named_ports.h"
#include "pmbus.h"

#include <errno.h>
#include <kernel/messaging.h>
#include <kernel/syscalls.h>
#include <pmos/helpers.h>
#include <pmos/ipc.h>
#include <pmos/load_data.h>
#include <pmos/memory.h>
#include <pmos/ports.h>
#include <pmos/system.h>
#include <stdlib.h>
#include <string.h>
#include <pmos/pmbus_object.h>
#include "elf/loader.h"
#include <elf.h>
#include <sys/auxv.h>

uint64_t loader_port = 0;
pmos_port_t request_port = 0;

void *load_data_kernel = NULL;

void init_load_data()
{
    long value;
    int result = peekauxval(AT_LOAD_DATA, &value);
    if (result < 0) {
        print_str("Loader: Could not get load data from auxval\n");
        return;
    }
    load_data_kernel = (void *)value;
}

struct Service;

struct module_descriptor_list {
    struct module_descriptor_list *next;
    uint64_t object_right;
    size_t size;
    char *cmdline;
    char *path;
    struct Service *service;
};

struct module_descriptor_list *module_list = NULL;

struct framebuffer {
    uint64_t framebuffer_addr;
    uint32_t framebuffer_width;
    uint32_t framebuffer_height;
    uint32_t framebuffer_pitch;
    uint32_t framebuffer_bpp;
    uint16_t framebuffer_memory_model;
    uint8_t framebuffer_red_mask_size;
    uint8_t framebuffer_red_mask_shift;
    uint8_t framebuffer_green_mask_size;
    uint8_t framebuffer_green_mask_shift;
    uint8_t framebuffer_blue_mask_size;
    uint8_t framebuffer_blue_mask_shift;
};

// TODO: Several framebuffers can be present. Only store one for now
struct framebuffer *fb = NULL;

struct module_descriptor_list *find_module(char *path)
{
    if (!path)
        return NULL;

    for (struct module_descriptor_list *l = module_list; l; l = l->next) {
        if (!l->path)
            continue;

        if (strcmp(path, l->path))
            continue;

        return l;
    }

    return NULL;
}   

struct load_tag_generic *get_load_tag(uint32_t tag, void *load_data)
{
    struct load_tag_generic *t = load_data;
    while (t->tag != LOAD_TAG_CLOSE) {
        if (t->tag == tag)
            return t;
        t = (struct load_tag_generic *)((unsigned char *)t + t->offset_to_next);
    }
    return NULL;
}

mem_object_t find_file(const char *path)
{
    if (!path)
        return 0;

    for (struct module_descriptor_list *l = module_list; l; l = l->next) {
        if (!l->path)
            continue;

        if (strcmp(path, l->path))
            continue;

        return l->object_right;
    }

    return 0;
}

void init_modules()
{
    struct load_tag_generic *t =
        get_load_tag(LOAD_TAG_LOAD_MODULES, load_data_kernel);
    if (t == NULL)
        return;

    struct load_tag_load_modules_descriptor *m = (struct load_tag_load_modules_descriptor *)t;

    for (size_t i = 0; i < m->modules_count; i++) {
        struct module_descriptor_list *d = malloc(sizeof(struct module_descriptor_list));
        if (d == NULL) {
            print_str("Loader: Could not allocate memory for module descriptor\n");
            return;
        }

        d->object_right = m->modules[i].memory_object_id;
        d->size      = m->modules[i].size;
        d->cmdline   = strdup((char *)m + m->modules[i].cmdline_offset);
        d->path      = strdup((char *)m + m->modules[i].path_offset);
        d->next      = module_list;
        d->service   = NULL;
        module_list  = d;

        if (!strcmp(d->cmdline, "init-config")) {
            parse_services(d);
        } else if (!strcmp(d->cmdline, "file")) {
            fs_add_module(d);
        } else if (strcmp(d->cmdline, "bootstrap")) {
            struct Service *s = NULL;
            parse_service(d->cmdline, d->path, &s);
            d->service = s;

            if (s) {
                print_str("Service; ");
                if (s->name) {
                    print_str("name: ");
                    print_str(s->name);
                }
                if (s->path) {
                    print_str(", path: ");
                    print_str(s->path);
                }
                if (s->description) {
                    print_str(", description: ");
                    print_str(s->description);
                }
                print_str(", state: ");
                print_hex(s->state);
                print_str(", run type: ");
                print_hex(s->run_type);
                print_str(", start on boot: ");
                print_hex(s->start_on_boot);
                print_str("\n");
            }
        }
    }

    print_fs_tree();
    match_services();
    publish_services();
}

uint64_t rsdp_desc = 0;

struct fdt_descriptor {
    uint64_t memory_object;
    uint32_t start_offset;
    uint32_t mem_object_size;
} fdt_desc = {};

pmos_right_t platform_right = INVALID_RIGHT;

void init_misc()
{
    do {
        struct load_tag_generic *t =
            get_load_tag(LOAD_TAG_FRAMEBUFFER, load_data_kernel);
        if (t == NULL)
            continue;

        fb = malloc(sizeof(struct framebuffer));
        if (fb == NULL)
            continue;

        struct load_tag_framebuffer *tt = (struct load_tag_framebuffer *)t;

        fb->framebuffer_addr             = tt->framebuffer_addr;
        fb->framebuffer_width            = tt->framebuffer_width;
        fb->framebuffer_height           = tt->framebuffer_height;
        fb->framebuffer_pitch            = tt->framebuffer_pitch;
        fb->framebuffer_bpp              = tt->framebuffer_bpp;
        fb->framebuffer_memory_model     = tt->memory_model;
        fb->framebuffer_red_mask_size    = tt->red_mask_size;
        fb->framebuffer_red_mask_shift   = tt->red_mask_shift;
        fb->framebuffer_green_mask_size  = tt->green_mask_size;
        fb->framebuffer_green_mask_shift = tt->green_mask_shift;
        fb->framebuffer_blue_mask_size   = tt->blue_mask_size;
        fb->framebuffer_blue_mask_shift  = tt->blue_mask_shift;
    } while (0);

    do {
        struct load_tag_rsdp *tr = (struct load_tag_rsdp *)get_load_tag(
            LOAD_TAG_RSDP, load_data_kernel);
        if (tr == NULL)
            continue;

        rsdp_desc = tr->rsdp;
    } while (0);

    do {
        struct load_tag_fdt *tr = (struct load_tag_fdt *)get_load_tag(
            LOAD_TAG_FDT, load_data_kernel);
        if (tr == NULL)
            continue;

        fdt_desc = (struct fdt_descriptor) {.memory_object   = tr->fdt_memory_object,
                                            .start_offset    = tr->start_offset,
                                            .mem_object_size = tr->mem_object_size};
    } while (0);

    do {
        struct load_tag_platform *tr = (struct load_tag_platform *)get_load_tag(
            LOAD_TAG_PLATFORM, load_data_kernel);
        if (tr == NULL)
            continue;

        platform_right = tr->platform_right_id;
    } while (0);
}

void provide_framebuffer(pmos_right_t right, uint32_t flags)
{
    if (!right)
        return;

    (void)flags;

    IPC_Framebuffer_Reply r = {
        .type = IPC_Framebuffer_Reply_NUM,
    };

    if (fb == NULL)
        r.result_code = -ENOSYS;
    else {
        r.result_code                  = 0;
        r.flags                        = 0;
        r.framebuffer_addr             = fb->framebuffer_addr;
        r.framebuffer_bpp              = fb->framebuffer_bpp;
        r.framebuffer_height           = fb->framebuffer_height;
        r.framebuffer_width            = fb->framebuffer_width;
        r.framebuffer_pitch            = fb->framebuffer_pitch;
        r.framebuffer_memory_model     = fb->framebuffer_memory_model;
        r.framebuffer_red_mask_size    = fb->framebuffer_red_mask_size;
        r.framebuffer_red_mask_shift   = fb->framebuffer_red_mask_shift;
        r.framebuffer_green_mask_size  = fb->framebuffer_green_mask_size;
        r.framebuffer_green_mask_shift = fb->framebuffer_green_mask_shift;
        r.framebuffer_blue_mask_size   = fb->framebuffer_blue_mask_size;
        r.framebuffer_blue_mask_shift  = fb->framebuffer_blue_mask_shift;
    }

    auto result = send_message_right(right, 0, &r, sizeof(r), NULL, SEND_MESSAGE_DELETE_RIGHT);
    if (result.result && (result.result != ENOENT))
        delete_right(right);
}


pmos_right_t posix_server_right = INVALID_RIGHT;

const char *posix_server_cmdline = "--bootstrapd_right $RIGHT0";

const char *posix_server_name = "processd";
void start_posix_server()
{
    const auto str = "Starting posix server...\n";
    pmos_kernel_debug_log(str, strlen(str));

    struct Service *s = find_service(posix_server_name);
    if (!s)
        return;

    if (!s->module)
        return;

    pmos_right_t receive_right;

    auto create_result = create_right(request_port, &receive_right, CREATE_RIGHT_SEND_ONCE);
    if (create_result.result)
        return;

    int result = start_service_request(s, posix_server_cmdline, strlen(posix_server_cmdline), &create_result.right);
    if (result) {
        delete_right(create_result.right);
        return;
    }

    pmos_right_t rights[4];

    Message_Descriptor reply_descr;
    IPC_Generic_Msg *reply_msg;
    result_t msg_result = get_message(&reply_descr, (unsigned char **)&reply_msg, request_port, NULL, rights);
    if (msg_result) {
        // failed to get message
        return;
    }

    free(reply_msg);
    posix_server_right = rights[0];
    print_str("Gotten posix server right...\n");
}

int create_pipe(pmos_right_t rights[2])
{
    int result = 0;

    IPC_Pipe_Open message = {
        .type           = IPC_Pipe_Open_NUM,
        .flags          = 0,
    };

    right_request_t reply_right = send_message_right(posix_server_right, request_port, &message, sizeof(message), NULL, 0);
    if (reply_right.result) {
        print_str("Loader: Failed to send IPC_Pipe_Open message to posix server\n");
        return -1;
    }

    pmos_right_t extra_rights[4];

    Message_Descriptor reply_descr;
    IPC_Generic_Msg *reply_msg;
    result_t msg_result = get_message(&reply_descr, (unsigned char **)&reply_msg, request_port, NULL, extra_rights);
    if (msg_result) {
        print_str("Loader: Failed to get reply message from posix server: ");
        print_hex(msg_result);
        print_str("\n");
        return -1;
    }

    if (reply_msg->type != IPC_Pipe_Open_Reply_NUM) {
        print_str("Loader: Received unexpected message type from posix server: ");
        print_hex(reply_msg->type);
        print_str("\n");
        result = -1;
        goto end;
    }

    IPC_Pipe_Open_Reply *reply = (IPC_Pipe_Open_Reply *)reply_msg;
    if (reply->result_code < 0) {
        print_str("Loader: Received error code from posix server: ");
        print_hex(reply->result_code);
        print_str("\n");
        result = -1;
        goto end;
    }

    rights[0] = extra_rights[0];
    rights[1] = extra_rights[1];

    extra_rights[0] = INVALID_RIGHT;
    extra_rights[1] = INVALID_RIGHT;

end:
    free(reply_msg);
    for (size_t i = 0; i < 4; ++i) {
        if (extra_rights[i] != INVALID_RIGHT) {
            delete_right(extra_rights[i]);
        }
    }
    return result;
}

pmos_right_t stdin_pipe[2] = {INVALID_RIGHT, INVALID_RIGHT}, stdout_pipe[2] = {INVALID_RIGHT, INVALID_RIGHT}, stderr_pipe[2] = {INVALID_RIGHT, INVALID_RIGHT};

void create_std_pipes()
{
    if (create_pipe(stdin_pipe) != 0) {
        print_str("Loader: Failed to create stdin pipe\n");
    }

    if (create_pipe(stdout_pipe) != 0) {
        print_str("Loader: Failed to create stdout pipe\n");
    }

    if (create_pipe(stderr_pipe) != 0) {
        print_str("Loader: Failed to create stderr pipe\n");
    }
}

void start_executables()
{
    struct module_descriptor_list *d = module_list;
    while (d != NULL) {
        struct module_descriptor_list *c = d;
        d                                = d->next;

        if (c->service) {
            if (c->service->instances.size > 0)
                // Service was started by something else before (processd)
                continue;

            switch (c->service->run_type) {
            case RUN_ALWAYS_ONCE:
                start_service(c->service, c->object_right, 0);
                break;
            case RUN_FIRST_MATCH_ONCE:
            case RUN_FOR_EACH_MATCH:
                hook_match_service(c->service, c->object_right);
                break;
            default:
                break;
            }
        }
    }
}

void set_print_callback(int result, const char * /* right_name */, pmos_right_t right)
{
    if (!result)
        set_print_syscalls(right);
}

static const char *log_port_name = "/pmos/stdout";
static char *vfsd_port_name      = "/pmos/vfsd";
static char *pmbus_port_name     = "/pmos/pmbus";

int default_callback(Message_Descriptor *desc, void *buff, pmos_right_t *reply_right,
                     pmos_right_t *extra_rights, void *, struct pmos_msgloop_data *)
{
    if (desc->size < 4) {
        print_str("Loader: Received a message that is too small...\n");
        return 0;
    }

    IPC_ACPI_Request_RSDT *ptr = (IPC_ACPI_Request_RSDT *)buff;

    switch (ptr->type) {
    case 0x60: {
        IPC_ACPI_RSDT_Reply reply = {};

        reply.type       = 0x61;
        reply.result     = -ENOSYS;
        reply.descriptor = 0;

        if (rsdp_desc != 0) {
            reply.result     = 0;
            reply.descriptor = rsdp_desc;
        }

        auto r = send_message_right(*reply_right, 0, &reply, sizeof(reply), NULL,
                                    SEND_MESSAGE_DELETE_RIGHT);
        if (!r.result)
            *reply_right = 0;
    } break;
    case IPC_FDT_Request_NUM: {
        IPC_FDT_Reply reply = {.type              = IPC_FDT_Reply_NUM,
                               .result            = -ENOSYS,
                               .fdt_mem_object_id = 0,
                               .object_offset     = 0,
                               .object_size       = 0};

        if (fdt_desc.memory_object != 0) {
            reply.result            = 0;
            reply.fdt_mem_object_id = fdt_desc.memory_object;
            reply.object_offset     = fdt_desc.start_offset;
            reply.object_size       = fdt_desc.mem_object_size;
        }

        auto r = send_message_right(*reply_right, 0, &reply, sizeof(reply), NULL,
                                    SEND_MESSAGE_DELETE_RIGHT);
        if (!r.result)
            *reply_right = 0;
    } break;
    // case 0x21: {
    //     IPC_Kernel_Named_Right_Notification *notif = (IPC_Kernel_Named_Right_Notification *)ptr;
    //     if (desc->size < sizeof(IPC_Kernel_Named_Right_Notification)) {
    //         print_str(
    //             "Loader: Received IPC_Kernel_Named_Right_Notification with unexpected size 0x");
    //         print_hex(desc->size);
    //         print_str("\n");
    //         break;
    //     }

    //     size_t msg_size = desc->size - sizeof(IPC_Kernel_Named_Right_Notification);

    //     if (strncmp(notif->port_name, log_port_name, msg_size) == 0) {
    //         set_print_syscalls(notif->port_num);
    //     } else if (strncmp(notif->port_name, vfsd_port_name, msg_size) == 0) {
    //         initialize_filesystem(notif->port_num);
    //     }
    // } break;
    // case IPC_Register_FS_Reply_NUM: {
    //     IPC_Register_FS_Reply *a = (IPC_Register_FS_Reply *)ptr;
    //     if (desc->size < sizeof(IPC_Register_FS_Reply)) {
    //         print_str("Loader: Received IPC_Register_FS_Reply of unexpected size 0x");
    //         print_hex(desc->size);
    //         print_str("\n");
    //         break;
    //     }

    //     if (fs_react_register_reply(a, desc->size, desc->sender) != 0) {
    //         print_str("Loader: Error registering filesystem\n");
    //     }
    //     break;
    // }
    // case IPC_Mount_FS_Reply_NUM: {
    //     IPC_Mount_FS_Reply *a = (IPC_Mount_FS_Reply *)ptr;
    //     if (desc->size < sizeof(IPC_Mount_FS_Reply)) {
    //         print_str("Loader: Received IPC_Mount_FS_Reply of unexpected size 0x");
    //         print_hex(desc->size);
    //         print_str("\n");
    //         break;
    //     }

    //     if (fs_react_mount_reply(a, desc->size, desc->sender) != 0) {
    //         print_str("Loader: Error mounting filesystem\n");
    //     }

    //     break;
    // }
    // case IPC_FS_Open_NUM: {
    //     IPC_FS_Open *a          = (IPC_FS_Open *)ptr;
    //     IPC_FS_Open_Reply reply = {.type = IPC_FS_Open_Reply_NUM};
    //     if (desc->size >= sizeof(IPC_FS_Open)) {
    //         int result = register_open_request(a, &reply);

    //         if (result != 0) {
    //             reply.result_code = result;
    //         }
    //         auto r = send_message_right(*reply_right, 0, &reply, sizeof(reply), NULL,
    //                                     SEND_MESSAGE_DELETE_RIGHT);
    //         if (!r.result)
    //             *reply_right = 0;
    //     } else {
    //         print_str("Loader: Received IPC_FS_Open of unexpected size 0x");
    //         print_hex(desc->size);
    //         print_str("\n");
    //     }

    //     break;
    // }
    // case IPC_FS_Resolve_Path_NUM: {
    //     IPC_FS_Resolve_Path *a = (IPC_FS_Resolve_Path *)ptr;
    //     if (desc->size < sizeof(IPC_FS_Resolve_Path)) {
    //         print_str("Loader: Received IPC_FS_Resolve_Path of unexpected size 0x");
    //         print_hex(desc->size);
    //         print_str("\n");
    //         break;
    //     }

    //     fs_react_resolve_path(a, desc->size, desc->sender);

    //     break;
    // }
    // case IPC_Read_NUM: {
    //     IPC_Read *a = (IPC_Read *)ptr;
    //     if (desc->size < sizeof(IPC_Read)) {
    //         print_str("Loader: Received IPC_Read of unexpected size 0x");
    //         print_hex(desc->size);
    //         print_str("\n");
    //         break;
    //     }

    //     fs_react_read(a, desc->size, desc->sender);

    //     break;
    // }
    // case IPC_FS_Dup_NUM: {
    //     IPC_FS_Dup *a = (IPC_FS_Dup *)ptr;
    //     if (desc->size < sizeof(IPC_FS_Dup)) {
    //         print_str("Loader: Received IPC_Dup of unexpected size 0x");
    //         print_hex(desc->size);
    //         print_str("\n");
    //         break;
    //     }

    //     fs_react_dup(a, desc->size, desc->sender);

    //     break;
    // }
    case IPC_Framebuffer_Request_NUM: {
        // Provide framebuffer
        IPC_Framebuffer_Request *a = (IPC_Framebuffer_Request *)ptr;
        if (desc->size < sizeof(IPC_Framebuffer_Request)) {
            print_str("Loader: Received IPC_Framebuffer_Request of unexpected size 0x");
            print_hex(desc->size);
            print_str("\n");
            break;
        }

        provide_framebuffer(*reply_right, a->flags);
        *reply_right = 0;

        break;
    }

    case IPC_Get_Named_Right_NUM: {
        IPC_Get_Named_Right *r = (IPC_Get_Named_Right *)ptr;
        if (desc->size < sizeof(IPC_Get_Named_Right)) {
            print_str("Loader: Received IPC_Get_Named_Right of unexpected size 0x");
            print_hex(desc->size);
            print_str("\n");
            break;
        }

        size_t length = desc->size - sizeof(IPC_Get_Named_Right);
        request_port_message(r->name, length, r->flags, *reply_right);
        *reply_right = 0;
        break;
    }

    case IPC_Name_Right_NUM: {
        IPC_Name_Right *r = (IPC_Name_Right *)ptr;
        if (desc->size < sizeof(IPC_Name_Right)) {
            print_str("Loader: Received IPC_Name_Right of unexpected size 0x");
            print_hex(desc->size);
            print_str("\n");
            break;
        }

        if (!*reply_right) {
            print_str("No reply port in IPC_Name_Right\n");
            break;
        }

        size_t length = desc->size - sizeof(IPC_Name_Right);
        auto result   = register_right(r->name, length, extra_rights[0]);

        IPC_Name_Right_Reply reply = {
            .type   = IPC_Name_Right_Reply_NUM,
            .flags  = 0,
            .result = result,
        };

        if (!result)
            extra_rights[0] = 0;

        auto send_result = send_message_right(*reply_right, 0, &reply, sizeof(reply), NULL,
                                              SEND_MESSAGE_DELETE_RIGHT);
        if (!send_result.result)
            *reply_right = 0;

        break;
    }

    default:
        print_str("Loader: Received unknown message with type ");
        print_hex(ptr->type);
        print_str(" from task ");
        print_hex(desc->sender);
        print_str(", with receive right ");
        print_hex(desc->sent_with_right);
        print_str("\n");
    }

    return 0;
}

pmos_right_t loader_right    = 0;
pmos_right_t namespace_right = 0;

struct pmos_msgloop_data msgloop_data;

void service_ports()
{
    auto result = request_port_callback(log_port_name, strlen(log_port_name), set_print_callback);
    if (result != SUCCESS) {
        print_str("Loader: could not request log port. Error: ");
        print_hex(result);
        print_str("\n");
        goto exit;
    }

    result = request_port_callback(pmbus_port_name, strlen(pmbus_port_name), pmbus_callback);
    if (result != SUCCESS) {
        print_str("Loader: could not request pmbus port. Error: ");
        print_hex(result);
        print_str("\n");
        goto exit;
    }

    // result = request_port_callback(vfsd_port_name, strlen(vfs_port_name), vfs_callback);
    // if (result != SUCCESS) {
    //     print_str("Loader: could not request vfsd port. Error: ");
    //     print_hex(result);
    //     print_str("\n");
    //     goto exit;
    // }

    // res = request_named_port(vfsd_port_name, strlen(vfsd_port_name), loader_port, 0);
    // if (res != SUCCESS) {
    //     print_str("Loader: could not request vfsd port. Error: ");
    //     print_hex(res);
    //     print_str("\n");
    //     goto exit;
    // }

    pmos_msgloop_tree_node_t n;
    pmos_msgloop_node_set(&n, 0, default_callback, NULL);
    pmos_msgloop_insert(&msgloop_data, &n);
    pmos_msgloop_loop(&msgloop_data);

exit:
}

#define BRED   "\e[1;31m"
#define BGRN   "\e[1;32m"
#define CRESET "\e[0m"

void mount_as_root();

int main()
{
    print_str(BGRN "Started init server" CRESET "\n");
    init_load_data();

    ports_request_t r = create_port(0, 0);
    loader_port       = r.port;
    if (r.result != SUCCESS) {
        print_str("Loader: could not create a port. Error: ");
        print_hex(r.result);
        print_str("\n");
        exit(1);
    }

    ports_request_t r2 = create_port(0, 0);
    request_port = r2.port;
    if (r2.result != SUCCESS) {
        print_str("Loader: could not create a port. Error: ");
        print_hex(r2.result);
        print_str("\n");
        exit(1);
    }

    auto create_result = create_right(loader_port, &loader_right, 0);
    if (create_result.result != SUCCESS) {
        print_str("Loader: failed to create loader right: ");
        print_hex(create_result.result);
        print_str("\n");
        exit(1);
    }

    char *loader_port_name = "/pmos/loader";
    int result = register_right(loader_port_name, strlen(loader_port_name), create_result.right);
    // res = loader_port, loader_port_name, strlen(loader_port_name), 0);
    if (result != SUCCESS) {
        print_str("Loader: could not name loader port. Error: ");
        print_hex(result);
        print_str("\n");
        exit(1);
    }

    create_result = create_right(loader_port, &namespace_right, 0);
    if (create_result.result != SUCCESS) {
        print_str("Loader: failed to create namespace right: ");
        print_hex(create_result.result);
        print_str("\n");
        exit(1);
    }

    auto kresult = set_right0(create_result.right);
    if (kresult != SUCCESS) {
        print_str("Loader: failed to set port 0: ");
        print_hex(kresult);
        print_str("\n");
        exit(1);
    }

    pmos_msgloop_initialize(&msgloop_data, loader_port);

    init_modules();
    init_misc();
    start_posix_server();
    create_std_pipes();
    mount_as_root();
    start_executables();

    service_ports();
}
