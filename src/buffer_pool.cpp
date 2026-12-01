#include "buffer_pool.h"

#include <utility>
#include <vector>

using namespace db;

BufferPoolManager::BufferPoolManager(DiskManager &disk, size_t pool_size)
    : disk_(disk), cache_(pool_size), nextpage_(disk.get_num_pages())
{
    pages.resize(pool_size);
    for (size_t i = 0; i < pool_size; i++)
    {
        free_frames_.push(i);
    }
}

BufferPoolManager::~BufferPoolManager()
{
    // Destruction is a clean-shutdown checkpoint. Explicit flush_all() is available
    // when callers need to observe and handle I/O errors before shutdown.
    try
    {
        flush_all();
    }
    catch (...)
    {
        // Destructors must not throw. A caller requiring error handling should call
        // flush_all() explicitly before destroying the buffer pool.
    }
}

PageId BufferPoolManager::fetch_next_page()
{
    return nextpage_.fetch_add(1);
}

/*
1. If page already cached in page_table, pin it and remove it from the LRU.
2. Otherwise use a free frame, or evict an unpinned LRU frame.
*/
Page *BufferPoolManager::fetch_page(PageId page_id)
{
    std::scoped_lock lock(latch_);

    auto it = page_table_.find(page_id);
    if (it != page_table_.end())
    {
        const size_t frame_id = it->second;
        cache_.remove(frame_id);

        Page &page = pages[frame_id];
        page.pin();
        return &page;
    }

    if (!free_frames_.empty())
    {
        const size_t frame_id = free_frames_.front();
        free_frames_.pop();
        return load_page_into_frame(page_id, frame_id);
    }

    size_t evicted_frame;
    if (!cache_.evict(evicted_frame))
    {
        return nullptr;
    }

    Page &evicted_page = pages[evicted_frame];
    if (evicted_page.is_dirty())
    {
        disk_.write_page(evicted_page);
        evicted_page.clear_dirty();
    }

    page_table_.erase(evicted_page.getId());
    return load_page_into_frame(page_id, evicted_frame);
}

void BufferPoolManager::unpin_page(PageId page_id)
{
    std::scoped_lock lock(latch_);

    auto it = page_table_.find(page_id);
    if (it == page_table_.end())
        return;

    Page &page = pages[it->second];
    page.unpin();
    if (page.pin_count() == 0)
    {
        cache_.add(it->second);
    }
}

void BufferPoolManager::flush_page(PageId page_id)
{
    std::scoped_lock lock(latch_);

    auto it = page_table_.find(page_id);
    if (it == page_table_.end())
        return;

    Page &page = pages[it->second];
    if (page.is_dirty())
    {
        disk_.write_page(page);
        page.clear_dirty();
    }
}

void BufferPoolManager::flush_all()
{
    std::scoped_lock lock(latch_);

    for (Page &page : pages)
    {
        if (page.getId() != INVALID_PAGE_ID && page.is_dirty())
        {
            disk_.write_page(page);
            page.clear_dirty();
        }
    }
}

Page *BufferPoolManager::load_page_into_frame(PageId page_id, size_t frame_id)
{
    Page &page = pages[frame_id];
    page.reset();
    page.setPageId(page_id);
    disk_.read_page(page_id, page);

    page_table_[page_id] = frame_id;
    page.pin();
    return &page;
}
