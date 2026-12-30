#include <interrupts/gdt.hh>

#include <sched/sched.hh>
#include <types.hh>
#include "interrupts.hh"
#include <x86_asm.hh>

namespace kernel::x86::interrupts
{

u32 segment_to_base(u64 segment)
{
    return ((segment >> 16) & 0xffffff) | ((segment >> 32) & 0xff000000);
}

u64 base_to_user_data_segment(u32 base)
{
    return 0x00cff2000000ffff | (((u64)base & 0xffffff) << 16) | (((u64)base & 0xff000000) << 32);
}

void gdt_set_cpulocal(sched::CPU_Info *c)
{
    if (!long_mode) {
        auto &gdt = c->cpu_gdt;
        gdt.kernel_gs =
            0x00cf92000000ffff | (((u64)c & 0xffffff) << 16) | (((u64)c & 0xff000000) << 32);
        asm volatile("movw %0, %%gs" : : "r"(KERNEL_GS_SEGMENT));
    } else {
       i64 gsbase = (i64)c;
        write_msr(0xC0000101, (u64)gsbase);
    }
    
    // TODO: TSS
}

u64 tss_to_base(void *tss, u16 limit)
{
    return 0x0040890000000000 | (((u64)tss & 0xffffff) << 16) | (((u64)tss & 0xff000000) << 32) |
           (u64)limit;
}

void *getTSS(u16 selector)
{
    auto cpu_struct = sched::get_cpu_struct();
    u64 *casual_ub  = (u64 *)&cpu_struct->cpu_gdt;
    return (void *)segment_to_base(casual_ub[selector / 8]);
}

struct GDTR {
    u16 limit;
    u32 base;
} PACKED;

#ifdef __i386__
void loadGDT(GDT *gdt, uint16_t limit)
{
    GDTR gdtr = {
        .limit = limit,
        .base  = (u32)gdt,
    };

    asm volatile("lgdt %0\n"
                 "jmp $0x08, $1f\n"
                 "1:\n"
                 "movw $0x10, %%ax\n"
                 "movw %%ax, %%ss\n"
                 "movw $0x23, %%ax\n"
                 "movw %%ax, %%ds\n"
                 "movw %%ax, %%es\n"
                 "movw $0x38, %%ax\n" // Kernel %gs
                 "movw %%ax, %%gs\n"
                 "movw $0x6B, %%ax\n"
                 "movw %%ax, %%fs\n" // User %fs
                 :
                 : "m"(gdtr)
                 : "memory", "eax");
}
#endif

void unbusyTSS(GDT *gdt) { gdt->tss &= ~(1ULL << 41); }

GDT::GDT()
{
    if (long_mode) {
        kernel_code = 0x00af9a000000ffff;

#ifdef __x86_64__
        kernel_thread_code = 0x00af9a000000ffff;
#endif
    } else {
        ring3_code64 = 0;
    }
}

void GDT::set_tss(void *tss, u16 limit)
{
    u64 low = 0x0040890000000000 | (((u64)tss & 0xffffff) << 16) | (((u64)tss & 0xff000000) << 32) |
              (u64)limit;
    #ifdef __x86_64__
    u64 high = (u64)tss >> 32;
    #else
    u64 high = (u32)-1;
    #endif   

    this->tss       = low;
    this->tss_high  = high;
}

void io_bitmap_enable()
{
    auto c = sched::get_cpu_struct();
    c->cpu_gdt.set_tss(c->tss_virt, PAGE_SIZE*3 - 1);
    ::loadTSS(x86::interrupts::TSS_SEGMENT);
}

void io_bitmap_disable()
{
    auto c = sched::get_cpu_struct();
    c->cpu_gdt.set_tss(c->tss_virt, PAGE_SIZE - 1);
    ::loadTSS(x86::interrupts::TSS_SEGMENT);
}

} // namespace kernel::x86::interrupts
