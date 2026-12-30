#pragma once
#include <types.hh>
#include "gdt.hh"

namespace kernel::x86::interrupts
{

extern "C" typedef void (*isr)(void);

constexpr u8 interrupt_gate_type = 0b1110;
constexpr u8 trap_gate_type      = 0b1111;

struct Gate_Descriptor {
    u16 offset_1;
    u16 segment_selector;
    u8 ist : 3;
    u8 reserved : 5;
    u8 gate_type : 4;
    u8 zero : 1;
    u8 dpl : 2;
    u8 present : 1;
    u16 offset_2;
    u32 offset_3;
    u32 reserved_1;

    Gate_Descriptor() = default;

    Gate_Descriptor(isr offset, u8 gate_type, u8 ist, u8 privilege_level,
                    u16 segment_selector = x86::interrupts::R0_CODE_SEGMENT)
        : offset_1((u64)(offset)), segment_selector(segment_selector), ist(ist), reserved(0),
          gate_type(gate_type), zero(0), dpl(privilege_level), present(1),
          offset_2((u64)(offset) >> 16), offset_3((u64)(offset) >> 32), reserved_1(0)
    {
    }

} PACKED ALIGNED(8);

struct IDT64 {
    Gate_Descriptor entries[256];

    void register_isr(u16 intno, isr isr_routine, u8 gate_type, u8 ist, u8 allowed_privilege_level)
    {
        entries[intno] = {isr_routine, gate_type, ist, allowed_privilege_level};
    }

    constexpr void invalidate_isr(u16 intno) { entries[intno] = {}; }
} PACKED ALIGNED(8);

struct IDT32 {
    u64 entries[256];
};

struct IDTR {
    u16 size;
    void *offset;
} __attribute__((packed));

inline void loadIDT(IDTR *IDT_desc) { asm volatile("lidt %0" : : "m"(*IDT_desc)); }

} // namespace kernel::x86::interrupts
