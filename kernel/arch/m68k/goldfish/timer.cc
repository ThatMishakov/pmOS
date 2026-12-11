#include <types.hh>
#include <memory/vmm.hh>
#include <memory/paging.hh>
#include <pmos/io.h>
#include <time/timers.hh>

using namespace kernel;

constexpr u32 TIMER_PHYS = 0xff006000;

u32 *timer_virt = nullptr;

constexpr unsigned TIMER_LOW = 0x00;
constexpr unsigned TIMER_HIGH = 0x01;
constexpr unsigned ALARM_LOW = 0x02;
constexpr unsigned ALARM_HIGH = 0x03;
constexpr unsigned CLEAR_INTERRUPT = 0x04;
constexpr unsigned CLEAR_ALARM = 0x05;

static u64 read_time()
{
    assert(timer_virt);

    u32 low = mmio_readl(timer_virt + TIMER_LOW);
    u32 high = mmio_readl(timer_virt + TIMER_HIGH);

    return ((u64)high << 32) | low;
}

static void write_alarm(u64 alarm)
{
    assert(timer_virt);

    u32 low = alarm & 0xffffffff;
    u32 high = (alarm >> 32) & 0xffffffff;

    mmio_writel(timer_virt + ALARM_HIGH, high);
    mmio_writel(timer_virt + ALARM_LOW, low);
}
static void clear_alarm()
{
    assert(timer_virt);
    mmio_writel(timer_virt + CLEAR_ALARM, 1);
}

struct GoldfishTimerSource final: time::TimeSource {
    virtual u64 get_absolute_time() const override
    {
        return read_time();
    }

    virtual const char *name() const override
    {
        return "Goldfish Timer";
    }

    virtual void init_as_main() override {}
};

static GoldfishTimerSource goldfish_timer;

struct GoldfishLocalTimer final: time::LocalTimer {
    virtual void set_deadline(u64 deadline_nanoseconds) override
    {
        write_alarm(deadline_nanoseconds);
    }

    virtual void cancel_deadline() override
    {
        clear_alarm();
    }

    virtual void init_as_main() override {}

    virtual const char *name() const override
    {
        return "Goldfish Timer";
    }
};
static GoldfishLocalTimer goldfish_local_timer;

void init_timer()
{
    void *mapping = vmm::kernel_space_allocator.virtmem_alloc(1);
    if (!mapping)
        panic("Failed to alloc virt space for goldfish TIMER!\n");

    static const paging::Page_Table_Arguments arg = {
        .readable = true,
        .writeable = true,
        .user_access = false,
        .global = false,
        .execution_disabled = true,
        .extra = PAGE_SPECIAL,
        .cache_policy = paging::Memory_Type::IONoCache,
    };
    paging::map_kernel_page(TIMER_PHYS, mapping, arg);
    timer_virt = (u32 *)mapping;


    time::kernel_timesource = &goldfish_timer;
    time::kernel_local_timer = &goldfish_local_timer;
}
