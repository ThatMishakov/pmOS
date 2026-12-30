#pragma once
#include <types.hh>

namespace kernel::x86::interrupts {

struct TSS64 {
    u32 reserved0 = 0;
    u64 rsp0      = 0;
    u64 rsp1      = 0;
    u64 rsp2      = 0;
    u64 reserved  = 0;
    u64 ist1      = 0;
    u64 ist2      = 0;
    u64 ist3      = 0;
    u64 ist4      = 0;
    u64 ist5      = 0;
    u64 ist6      = 0;
    u64 ist7      = 0;
    u64 reserved1 = 0;
    u16 reserved2 = 0;
    u16 iopb      = PAGE_SIZE;
} PACKED;

struct TSS32 {
    u32 link {};
    u32 esp0 {};
    u32 ss0 {0x10};
    u32 esp1 {};
    u32 ss1 {};
    u32 esp2 {};
    u32 ss2 {};
    u32 cr3 {};
    u32 eip {};
    u32 eflags {};
    u32 eax {};
    u32 ecx {};
    u32 edx {};
    u32 ebx {};
    u32 esp {};
    u32 ebp {};
    u32 esi {};
    u32 edi {};
    u32 es {0x10};
    u32 cs {0x08};
    u32 ss {0x10};
    u32 ds {0x10};
    u32 fs {0x10};
    u32 gs {0x38};
    u32 ldt {};
    u16 trap {};
    u16 iomap_base {PAGE_SIZE};
    u32 ssp {};
};
static_assert(sizeof(TSS32) == 108);

} // namespace kernel::x86::interrupts
