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

#include <configuration.h>
#include <dtb/dtb.h>
#include <interrupts/interrupts.h>
#include <kernel/block.h>
#include <kernel/types.h>
#include <pci/pci.h>
#include <pmos/helpers.h>
#include <pmos/ipc.h>
#include <pmos/ports.h>
#include <pmos/special.h>
#include <pmos/system.h>
#include <pthread.h>
#include <serial.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <timers/hpet.h>
#include <timers/timers.h>
#include <pmos/pmbus_helper.h>
#include <virtio/virtio.h>

char *exec = NULL;

#define CONTROL_PORT 10

pmos_port_t main_port          = 0;
pmos_port_t configuration_port = 0;

const char *devicesd_port_name = "/pmos/devicesd";

void request_pci_devices(Message_Descriptor *desc, IPC_Request_PCI_Devices *d,
                         pmos_right_t reply_right);
void publish_object_reply(Message_Descriptor *desc, IPC_BUS_Publish_Object_Reply *r);

bool init_acpi();

void *shutdown_thread(void *);

pmos_right_t main_receive_right = 0;
pmos_right_t main_right = 0;

int default_callback(Message_Descriptor *desc, void *msg_buff, pmos_right_t *reply_right,
                     pmos_right_t *other_rights, void *, struct pmos_msgloop_data *)
{
    if (desc->size >= sizeof(IPC_Generic_Msg)) {
        switch (((IPC_Generic_Msg *)msg_buff)->type) {
        case IPC_Request_Int_NUM: {
            if (desc->size != sizeof(IPC_Request_Int))
                printf("[devicesd] Warning: Message from PID %lx does no have the right size"
                       "(%lx)\n",
                       desc->sender, desc->size);
            // TODO: Add more checks & stuff

            IPC_Request_Int *m = (IPC_Request_Int *)msg_buff;

            request_interrupts_for(desc, m, *reply_right);
            *reply_right = 0;
        } break;
        case IPC_Request_Serial_NUM: {
            IPC_Request_Serial *m = (IPC_Request_Serial *)msg_buff;
            request_serial(desc, m, *reply_right);
            *reply_right = 0;
        } break;
        // case IPC_Request_PCI_Devices_NUM:
        //     request_pci_devices(desc, (IPC_Request_PCI_Devices *)msg_buff, *reply_right);
        //     *reply_right = 0;
        //     break;
        // case IPC_Kernel_Named_Port_Notification_NUM:
        //     named_port_notification(desc, (IPC_Kernel_Named_Port_Notification *)msg_buff,
        //                             other_rights[0]);
        //     other_rights[0] = 0;
        //     break;
        // default:
            printf("[devicesd] Warning: Received unknown message %x from PID %li\n",
                   ((IPC_Generic_Msg *)msg_buff)->type, desc->sender);
            break;
        }
    }

    return PMOS_MSGLOOP_CONTINUE;
}

struct pmos_msgloop_data main_msgloop_data;
struct pmbus_helper *pmbus_helper = NULL;

void publish_finalize()
{
    pmos_bus_object_t *bus_object = NULL;

    bus_object = pmos_bus_object_create();
    if (!bus_object) {
        fprintf(stderr, "Failed to create pmbus object for devicesd\n");
        goto end;
    }

    if (!pmos_bus_object_set_name(bus_object, "devicesd_finalized")) {
        fprintf(stderr, "Failed to set name for devicesd pmbus object\n");
        goto end;
    }

    if (!pmos_bus_object_set_property_string(bus_object, "subsystem", "devicesd")) {
        fprintf(stderr, "Failed to set subsystem for devicesd pmbus object\n");
        goto end;
    }

    if (!pmos_bus_object_set_property_string(bus_object, "status", "ready")) {
        fprintf(stderr, "Failed to set status for devicesd pmbus object\n");
        goto end;
    }

    right_request_t req = dup_right(main_right);
    if (req.result) {
        fprintf(stderr, "Failed to dup right for devicesd pmbus object: %i (%s)\n", (int)req.result, strerror(-req.result));
        goto end;
    }

    int result = pmbus_helper_publish(pmbus_helper, bus_object, req.right, NULL, NULL);
    bus_object = NULL;
    if (result < 0) {
        fprintf(stderr, "Failed to publish devicesd pmbus object: %i (%s)\n", result, strerror(-result));
        goto end;
    }
end:
    if (bus_object)
        pmos_bus_object_free(bus_object);
}

pmos_right_t platform_right = INVALID_RIGHT;

void usage()
{
    printf("Usage: %s [args] - initializes and manages devices in pmOS.\n"
           " Supported arguments:\n"
           "   --platform-right <platform_right>\n",
           exec ? exec : "");
    exit(0);
}

static void parse_args(int argc, char **argv)
{
    exec = argv[0];

    for (int i = 1; i < argc; ++i) {
        char *arg = argv[i];

        if (!strcmp(arg, "--platform-right")) {
            ++i;
            if (i >= argc) {
                fprintf(stderr, "Missing argument for --platform-right\n");
                exit(1);
            }

            platform_right = strtoull(argv[i], NULL, 0);
        } else if (!strcmp(arg, "--help")) {
            usage();
        } else {
            fprintf(stderr, "Unknown argument: %s\n", arg);
            usage();
        }
    }
}

void init_platform()
{
    if (init_acpi())
        return;

    #ifdef __m68k__
    // TODO!
    uint32_t phys_addr = 0xff010000;
    uint32_t interrupt_base = 40;
    for (int i = 0; i < 128; ++i)
        virtio_init_device(phys_addr + i*0x200, interrupt_base + i, false, false);
    #endif
}

int main(int argc, char **argv)
{
    printf("Hello from devicesd!. My PID: %lx\n", get_task_id());

    parse_args(argc, argv);

#if defined(__x86_64__) || defined(__i386__)
    pmos_request_io_permission();
#endif
    // request_priority(0);
    {
        ports_request_t req;
        req = create_port(TASK_ID_SELF, 0);
        if (req.result != SUCCESS) {
            printf("Error creating port %li\n", req.result);
            return 0;
        }
        configuration_port = req.port;

        req = create_port(TASK_ID_SELF, 0);
        if (req.result != SUCCESS) {
            printf("Error creating port %li\n", req.result);
            return 0;
        }
        main_port = req.port;

        auto right_req = create_right(req.port, &main_receive_right, 0);
        if (right_req.result) {
            printf("Error creating right %i\n", (int)req.result);
            return 0;
        }
        main_right = right_req.right;
    }

    pmos_msgloop_initialize(&main_msgloop_data, main_port);

    pmbus_helper = pmbus_helper_create(&main_msgloop_data);
    if (!pmbus_helper) {
        printf("Failed to initialize pmbus helper!\n");
        return 0;
    }

    init_platform();


    init_dtb();
    init_serial();
    publish_finalize();

    // init_ioapic();
    // init_timers();

    // TODO: Works, but needs PCI initialization first
    // if (acpi_revision != -1)
    //    init_lai();

    // Get messages

    {
        right_request_t req = dup_right(main_right);
        if (req.result) {
            printf("Error duping right for naming: %i\n", (int)req.result);
            return 0;
        }

        result_t r = name_right(req.right, devicesd_port_name, strlen(devicesd_port_name), 0);
        if (r != SUCCESS) {
            printf("Error %i naming right\n", (int)r);
            return 0;
        }
    }

    // --------------------------------------------------
    // pthread_t thread;
    // pthread_create(&thread, NULL, shutdown_thread, NULL);
    // pthread_detach(thread);
    // --------------------------------------------------

    pmos_msgloop_tree_node_t n;
    pmos_msgloop_node_set(&n, 0, default_callback, &main_msgloop_data);
    // pmos_msgloop_node_set(&n, main_receive_right, default_callback, &main_msgloop_data);
    pmos_msgloop_insert(&main_msgloop_data, &n);
    pmos_msgloop_loop(&main_msgloop_data);

    printf("devicesd main return 0\n");
    return 0;
}
