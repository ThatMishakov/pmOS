#pragma once
#include <types.hh>

namespace kernel::paging {

/// @brief Memory mapping type
enum class Memory_Type { Normal, MemoryNoCache, IONoCache, Framebuffer, IORelaxed, IOPosted };

/// @brief Arguments for mapping of pages
struct Page_Table_Arguments {
    u8 readable : 1           = 1;
    u8 writeable : 1          = 0;
    u8 user_access : 1        = 0;
    u8 global : 1             = 0;
    u8 execution_disabled : 1 = 0;
    u8 extra : 2              = 0;
    Memory_Type cache_policy  = Memory_Type::Normal;
};

struct Page_Info;

class Page_Table;
class TLBShootdownContext;
class Mem_Object;

class Is32BitOnlyArch {};

// Arch-generic pointer to the physical address of the top-level page table
#if defined(__i386__) || defined(__m68k__)
using ptable_top_ptr_t = u32;
#else
using ptable_top_ptr_t = u64;
#endif

} // namespace kernel::paging
