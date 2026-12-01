#include "disk_manager.h"

#include <cstring>
#include <limits>
#include <stdexcept>

using namespace db;

DiskManager::DiskManager(const std::string &db_file)
    : stream_(db_file, std::ios::in | std::ios::out | std::ios::binary)
{
    if (!stream_)
    {
        // Opening with out creates a missing file. Reopen it for random access.
        std::ofstream create(db_file, std::ios::out | std::ios::binary);
        if (!create)
        {
            throw std::runtime_error("Unable to create database file: " + db_file);
        }
        create.close();

        stream_.open(db_file, std::ios::in | std::ios::out | std::ios::binary);
    }

    if (!stream_)
    {
        throw std::runtime_error("Unable to open database file: " + db_file);
    }
}

PageId DiskManager::get_num_pages()
{
    stream_.clear();
    stream_.seekg(0, std::ios::end);

    const std::streampos end = stream_.tellg();
    if (end < 0)
    {
        throw std::runtime_error("Unable to determine database file size");
    }

    stream_.clear();
    stream_.seekg(0, std::ios::beg);

    const auto bytes = static_cast<std::uint64_t>(end);
    return static_cast<PageId>((bytes + PAGE_SIZE - 1) / PAGE_SIZE);
}

void DiskManager::read_page(PageId page_id, Page &page)
{
    if (page_id > static_cast<PageId>(std::numeric_limits<std::streamoff>::max() / PAGE_SIZE))
    {
        throw std::out_of_range("Page ID is too large to read");
    }

    const auto offset = static_cast<std::streamoff>(page_id * PAGE_SIZE);

    // A short read (including a page beyond EOF) must not leave stale frame bytes.
    std::memset(page.data(), 0, PAGE_SIZE);

    stream_.clear();
    stream_.seekg(offset, std::ios::beg);
    if (!stream_)
    {
        throw std::runtime_error("Unable to seek to database page");
    }

    stream_.read(reinterpret_cast<char *>(page.data()), PAGE_SIZE);

    if (stream_.bad())
    {
        throw std::runtime_error("I/O error while reading database page");
    }

    // EOF/fail is expected when reading an unwritten page. Keep the zero-filled tail.
    stream_.clear();
}

void DiskManager::write_page(const Page &page)
{
    if (page.getId() == INVALID_PAGE_ID ||
        page.getId() > static_cast<PageId>(std::numeric_limits<std::streamoff>::max() / PAGE_SIZE))
    {
        throw std::out_of_range("Invalid page ID for database write");
    }

    const auto offset = static_cast<std::streamoff>(page.getId() * PAGE_SIZE);

    stream_.clear();
    stream_.seekp(offset, std::ios::beg);
    if (!stream_)
    {
        throw std::runtime_error("Unable to seek to database page for writing");
    }

    stream_.write(reinterpret_cast<const char *>(page.data()), PAGE_SIZE);
    stream_.flush();

    if (!stream_)
    {
        throw std::runtime_error("I/O error while writing database page");
    }
}
