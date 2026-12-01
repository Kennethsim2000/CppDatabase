// ================================
// File: include/db/buffer_pool.h
// Caches pages in memory and coordinates disk I/O
// ================================
#pragma once

#include <atomic>
#include <mutex>
#include <queue>
#include <unordered_map>
#include <vector>

#include "disk_manager.h"
#include "lru_replacer.h"

namespace db
{
    class BufferPoolManager
    {
    public:
        explicit BufferPoolManager(DiskManager &disk, size_t pool_size);
        ~BufferPoolManager();

        PageId fetch_next_page();

        // Fetch a page into memory (pin it), can be used to read or write from it.
        Page *fetch_page(PageId page_id);

        // Unpin page (allow eviction).
        void unpin_page(PageId page_id);

        void flush_page(PageId page_id);
        void flush_all();

        Page *load_page_into_frame(PageId page_id, size_t frame_id);

    private:
        DiskManager &disk_;
        std::mutex latch_;
        std::vector<Page> pages;
        std::unordered_map<PageId, size_t> page_table_;
        LRUReplacer cache_;
        std::atomic<PageId> nextpage_;
        std::queue<size_t> free_frames_;
    };
}
