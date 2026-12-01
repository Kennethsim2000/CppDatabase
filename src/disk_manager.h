// ================================
// File: include/db/disk_manager.h
// Responsible for reading/writing pages to disk
// ================================
#pragma once

#include <fstream>
#include <string>

#include "page.h"

namespace db
{
    class DiskManager
    {
    public:
        explicit DiskManager(const std::string &db_file);

        // Read a page from disk into memory. Unwritten pages are returned as zeroes.
        void read_page(PageId page_id, Page &page);

        // Write a complete page to disk and flush the stream.
        void write_page(const Page &page);

        // Number of page-sized slots currently represented by the database file.
        PageId get_num_pages();

    private:
        std::fstream stream_;
    };
}
