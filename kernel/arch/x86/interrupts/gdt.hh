#pragma once
#include <types.hh>

namespace kernel
{
namespace sched
{
    struct CPU_Info;
}

namespace x86::interrupts
{

constexpr unsigned R3_LEGACY_CODE_SEGMENT     = 0x18 | 0x03;
constexpr unsigned R3_DATA_SEGMENT            = 0x20 | 0x03;
constexpr unsigned R3_CODE_SEGMENT            = 0x28 | 0x03;
constexpr unsigned R0_CODE_SEGMENT            = 0x08;
constexpr unsigned R0_DATA_SEGMENT            = 0x10;
constexpr unsigned TSS_SEGMENT                = 0x48;
constexpr unsigned KERNEL_THREAD_CODE_SEGMENT = 0x58;
constexpr unsigned USER_FS_SEGMENT            = 0x6B;
constexpr unsigned KERNEL_GS_SEGMENT          = 0x38;

struct GDT {
    u64 null               = 0;                    // 0x00
    u64 kernel_code        = 0x00cf9a000000ffff;   // 0x08
    u64 kernel_data        = 0x00cf92000000ffff;   // 0x10
    u64 ring3_code32       = 0x00cffa000000ffff;   // 0x1b
    u64 ring3_data         = 0x00cff2000000ffff;   // 0x23
    u64 ring3_code64       = 0x00affa000000ffff;   // 0x2b
    u64 ring3_data_alt     = 0x00cff2000000ffff;   // 0x33
    u64 kernel_gs          = 0x00cf92000000ffff;   // 0x38
    u64 kernel_code32      = 0x00cf9a000000ffff;   // 0x40
    u64 tss                = 0;                    // 0x48
    u64 tss_high           = 0;                    // 0x50
    u64 kernel_thread_code = 0x00cf9a000000ffff;   // 0x58
    u64 user_gs            = 0x00cff2000000ffff;   // 0x63
    u64 user_fs            = 0x00cff2000000ffff;   // 0x6b

#ifdef __i386__
    u64 nmi_tss            = 0;                    // 0x70
    u64 double_fault_tss   = 0;                    // 0x78
    u64 machine_check_tss  = 0;                    // 0x80
    u64 debug_tss          = 0;                    // 0x88
    u64 stack_fault_tss    = 0;                    // 0x90
#endif

    GDT();
    void set_tss(void *tss, u16 limit);
};

constexpr unsigned NMI_TSS_SEGMENT           = 0x70;
constexpr unsigned DOUBLE_FAULT_TSS_SEGMENT  = 0x78;
constexpr unsigned MACHINE_CHECK_TSS_SEGMENT = 0x80;
constexpr unsigned DEBUG_TSS_SEGMENT         = 0x88;
constexpr unsigned STACK_FAULT_TSS_SEGMENT   = 0x90;

u32 segment_to_base(u64 segment);
u64 base_to_user_data_segment(u32 base);
u64 base_to_kernel_data_segment(u32 base);
u64 tss_to_base(void *tss, u16 limit);
void *getTSS(u16 selector);

extern "C" void loadGDT(GDT *gdt, u16 limit = sizeof(GDT) - 1);
void loadTSS();
void gdt_set_cpulocal(sched::CPU_Info *c);
void unbusyTSS(GDT *gdt);

} // namespace x86::interrupts
} // namespace kernel
