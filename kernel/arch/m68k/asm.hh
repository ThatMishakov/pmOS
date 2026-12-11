#pragma once

static inline void flush_i_d()
{
    asm("movec %%cacr, %%d0\n\t"
        "oriw %0,%%d0\n\t"
        "movec %%d0,%%cacr"
        :
        : "i"(0x808)
        : "d0", "memory");
}

static inline u32 cacr_read()
{
    u32 val;
    asm("movec %%cacr, %0" : "=d"(val) : : "memory");
    return val;
}

static inline void cacr_write(u32 val)
{
    asm("movec %0, %%cacr" : : "d"(val) : "memory");
}

static inline void flush_m68030(void *virt_addr)
{
    register void *a0 asm("%a0") = virt_addr;

    asm(".word 0xf010, 0x0810\n\t" // pflush #7, #7, (A0)
        "nop\n\t"
        :
        : "r"(a0)
        : "memory");
}

static inline void m68030_flush_user_page(void *uva)
{
    __asm__ volatile (
        "pflush #1,#3,(%0)\n\t"
        "nop\n\t"
        :
        : "a" (uva)
        : "memory"
    );
}

static inline void m68030_flush_user_all()
{
    __asm__ volatile (
        "pflush #1,#3\n\t"
        "nop\n\t"
        :
        :
        : "memory"
    );
}

static inline void m68040_cpushp_dc(unsigned long phys_page)
{
    asm volatile(
        ".chip 68040\n\t"
        "cpushp %%dc, (%0)\n\t"
        ".chip 68k"
        :: "a"(phys_page) : "memory"
    );
}

static inline void m68040_cpushl_dc(unsigned long phys_addr)
{
    asm volatile(
        ".chip 68040\n\t"
        "cpushl %%dc, (%0)\n\t"
        ".chip 68k"
        :: "a"(phys_addr) : "memory"
    );
}

static inline void flush_tlb()
{
    asm("pflusha");
}

static inline void m68040_flush_tlb()
{
    asm volatile(
        ".chip 68040\n\t"
        "pflusha\n\t"
        ".chip 68k"
        ::: "memory"
    );
}

static inline void flush_m68040(void *virt_addr)
{
    asm volatile(
        ".chip 68040\n\t"
        "pflush (%0)\n\t"
        ".chip 68k"
        :
        : "a"(virt_addr)
        : "memory");
}

static inline void m68040_flush_non_global()
{
    asm volatile(
        ".chip 68040\n\t"
        "pflushan\n\t"
        ".chip 68k"
        ::: "memory"
    );
}

static inline void set_dfc(unsigned long dfc)
{
    asm volatile(
        "movec %0,%%dfc\n\t"
        :
        : "r"(dfc)
        : "memory");
}
static inline void set_sfc(unsigned long sfc)
{
    asm volatile(
        "movec %0,%%sfc\n\t"
        :
        : "r"(sfc)
        : "memory");
}
