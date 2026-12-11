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

#include "vmm.hh"
#include <inttypes.h>

#include "paging.hh"
#include "pmm.hh"

#include <assert.h>
#include <errno.h>
#include <kern_logger/kern_logger.hh>

using namespace kernel;

namespace kernel::vmm
{

void virtmem_fill_initial_tags()
{
    for (size_t i = 0; i < virtmem_initial_segments; ++i) {
        virtmem_return_tag(&virtmem_initial_tags[i]);
    }
}

VirtmemBoundaryTag *virtmem_get_free_tag()
{
    if (virtmem_available_tags_list.empty())
        return nullptr;

    VirtmemBoundaryTag *tag = &*virtmem_available_tags_list.begin();
    VirtMemFreelist::remove(tag);
    virtmem_available_tags_count--;
    return tag;
}

void virtmem_return_tag(VirtmemBoundaryTag *tag)
{
    virtmem_available_tags_list.push_front(tag);
    virtmem_available_tags_count++;
}

void virtmem_init(void *virtmem_base, size_t virtmem_size, const ReservedEntry *reserved, size_t reserved_count)
{
    assert(!((ulong)virtmem_base % PAGE_SIZE));
    assert(!(virtmem_size % PAGE_SIZE));

    kernel_space_allocator.init();

    virtmem_fill_initial_tags();

    void *current = virtmem_base;
    for (size_t i = 0; i < reserved_count; ++i) {
        auto entry = reserved[i];
        assert(!((ulong)entry.virt_start % PAGE_SIZE));
        assert(!(entry.size % PAGE_SIZE));

        if (current != entry.virt_start) {
            size_t size = (char *)entry.virt_start - (char *)current;

            auto tag   = virtmem_get_free_tag();
            tag->base  = (ulong)current;
            tag->size  = size;
            tag->state = VirtmemBoundaryTag::State::FREE;
            virtmem_link_tag(kernel_space_allocator.segment_ll_dummy_head.segment_prev, tag);
            kernel_space_allocator.virtmem_add_to_free_list(tag);
            log::serial_logger.printf("Kernel vmm: adding %" PRIx64 " size %" PRIx64 " FREE\n", tag->base, tag->size);
        }

        auto tag   = virtmem_get_free_tag();
        tag->base = (ulong)entry.virt_start;
        tag->size = entry.size;
        tag->state = VirtmemBoundaryTag::State::ALLOCATED;
        virtmem_link_tag(kernel_space_allocator.segment_ll_dummy_head.segment_prev, tag);
        kernel_space_allocator.virtmem_save_to_alloc_hashtable(tag);
        log::serial_logger.printf("Kernel vmm: adding %" PRIx64 " size %" PRIx64 " ALLOCATED\n", tag->base, tag->size);
        current = (char *)entry.virt_start + entry.size;
    }

    if (((char *)current) != ((char *)virtmem_base + virtmem_size)) {
        size_t size = ((char *)virtmem_base + virtmem_size) - ((char *)current);

        auto tag   = virtmem_get_free_tag();
        tag->base  = (ulong)current;
        tag->size  = size;
        tag->state = VirtmemBoundaryTag::State::FREE;
        virtmem_link_tag(kernel_space_allocator.segment_ll_dummy_head.segment_prev, tag);
        kernel_space_allocator.virtmem_add_to_free_list(tag);
        log::serial_logger.printf("Kernel vmm: adding %" PRIx64 " size %" PRIx64 " FREE\n", tag->base, tag->size);
    }
}

int virtmem_ensure_tags(size_t size)
{
    if (virtmem_available_tags_count >= size)
        return 0;

    // Allocate a page and slice it into boundary tags
    // Find the smallest tag and take the first page out of it
    if (kernel_space_allocator.virtmem_freelist_bitmap == 0)
        // No free tags
        return -ENOMEM;

    int idx    = kernel_space_allocator.first_bit(kernel_space_allocator.virtmem_freelist_bitmap) - 1;
    auto &list = kernel_space_allocator.virtmem_freelists[idx];
    auto tag   = &*list.begin();

    const auto addr = tag->base;
    phys_addr_t page_phys   = -1UL;

    page_phys = pmm::get_memory_for_kernel(1);
    if (page_phys == -1UL)
        return -ENOMEM;

    paging::Page_Table_Arguments pta = {
        .readable           = true,
        .writeable          = true,
        .user_access        = false,
        .global             = false,
        .execution_disabled = true,
        .extra              = 0,
    };
    auto result = map_kernel_page(page_phys, (void *)addr, pta);
    if (result) {
        pmm::free_memory_for_kernel(page_phys, 1);
        return result;
    }

    // Slice the page into boundary tags
    const ulong page_size = PAGE_SIZE;
    VirtmemBoundaryTag *new_tags = (VirtmemBoundaryTag *)addr;
    for (size_t i = 0; i < page_size / sizeof(VirtmemBoundaryTag); ++i) {
        virtmem_return_tag(&new_tags[i]);
    }

    // Add a new boundary tag
    if (tag->size == page_size) {
        // Boundary tag is an exact fit. Take it out of free and mark as used
        kernel_space_allocator.virtmem_remove_from_free_list(tag);

        tag->state = VirtmemBoundaryTag::State::ALLOCATED;
        kernel_space_allocator.virtmem_save_to_alloc_hashtable(tag);
    } else {
        auto new_tag   = virtmem_get_free_tag();
        new_tag->base  = tag->base;
        new_tag->size  = page_size;
        new_tag->state = VirtmemBoundaryTag::State::ALLOCATED;

        tag->base += page_size;
        tag->size -= page_size;
        virtmem_link_tag(tag->segment_prev, new_tag);
        kernel_space_allocator.virtmem_save_to_alloc_hashtable(new_tag);

        // If the old tag freelist index is different, move it
        int new_idx = kernel_space_allocator.virtmem_freelist_index(tag->size);
        if (new_idx != idx) {
            VirtMemFreelist::remove(tag);
            if (list.empty())
                // Mark the list as empty
                kernel_space_allocator.virtmem_freelist_bitmap &= ~(1UL << idx);

            kernel_space_allocator.virtmem_add_to_free_list(tag);
        }
    }

    // Allocate more in case 1024 isn't enough
    return virtmem_ensure_tags(size);
}

void virtmem_link_tag(VirtmemBoundaryTag *prev, VirtmemBoundaryTag *next)
{
    // Since only PAGE_SIZE is used for now...
    assert(!(prev->base % PAGE_SIZE));
    assert(!(prev->size % PAGE_SIZE));
    assert(!(next->base % PAGE_SIZE));
    assert(!(next->size % PAGE_SIZE));

    next->segment_prev               = prev;
    next->segment_next               = prev->segment_next;
    prev->segment_next->segment_prev = next;
    prev->segment_next               = next;
}

void virtmem_unlink_tag(VirtmemBoundaryTag *tag)
{
    tag->segment_prev->segment_next = tag->segment_next;
    tag->segment_next->segment_prev = tag->segment_prev;
}

} // namespace kernel::vmm