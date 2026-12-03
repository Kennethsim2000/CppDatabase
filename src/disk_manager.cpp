#include "disk_manager.h"
#include "iostream"
#include <cstring>
#include <limits>
#include <stdexcept>

using namespace db;

DiskManager::DiskManager(const std::string &db_file) : stream_(db_file, std::ios::in | std::ios::out | std::ios::binary)
{
    if (!stream_) // check if opening failed, can mean file does not exist, permission issue or some other I/O errors
    {
        std::fstream create(db_file, std::ios::out | std::ios::binary); // create the file if does not exist
        // this opens the file in write mode only
        create.close(); // immediately close it

        stream_.open(db_file, std::ios::in | std::ios::out | std::ios::binary); // reopen it properly
        if (!stream_)
        {
            throw std::runtime_error("Error opening file: " + db_file);
        }
    }
};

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

    size_t offset = page_id * PAGE_SIZE;
    stream_.clear();
    stream_.seekg(offset, std::ios::beg);
    if (!stream_)
    {
        throw std::runtime_error("Error seeking to database page");
    }

    // reads the stream raw bytes into the page
    stream_.read(reinterpret_cast<char *>(page.data()), PAGE_SIZE);
    // page.data() returns uint8_t*, read() expects char*

    if (stream_.bad())
    {
        throw std::runtime_error("Error reading database page");
    }

    std::streamsize bytes_read = stream_.gcount();
    if (bytes_read < PAGE_SIZE) // handle partial reads
    {
        std::memset(page.data() + bytes_read, 0, PAGE_SIZE - bytes_read);
        stream_.clear(); // clear EOF flag
        // used to reset the error flags of the stream
        // when an IO operation fails, the stream object sets one or more internal error flags, such as failbit, eofbit, badbit.
    }

}

void DiskManager::write_page(const Page &page)
{
    if (page.getId() == INVALID_PAGE_ID ||
        page.getId() > static_cast<PageId>(std::numeric_limits<std::streamoff>::max() / PAGE_SIZE))
    {
        throw std::out_of_range("Invalid page ID for database write");
    }

    size_t offset = page.getId() * PAGE_SIZE;
    stream_.clear();
    stream_.seekp(offset, std::ios::beg);
    if (!stream_)
    {
        throw std::runtime_error("Error seeking to database page for writing");
    }

    stream_.write(reinterpret_cast<const char *>(page.data()), PAGE_SIZE);

    if (!stream_)
    {
        throw std::runtime_error("Error writing page to disk");
    }
    stream_.flush(); // forcefully write any data currently held in the stream's internal buffer to its final destination
    if (!stream_)
    {
        throw std::runtime_error("Error flushing database page to disk");
    }
}