#include "table_heap.h"
#include "catalog.h"

#include <algorithm>
#include <stdexcept>
#include "index/b_plus_tree.h"

using namespace db;

namespace
{
    constexpr std::uint32_t TABLE_DIRECTORY_MAGIC = 0x54484431; // "THD1"
    constexpr std::size_t DIRECTORY_HEADER_SIZE = 2 * sizeof(std::uint32_t);
    constexpr std::size_t MAX_DIRECTORY_PAGES =
        (PAGE_SIZE - DIRECTORY_HEADER_SIZE) / sizeof(PageId);
}

TableHeap::TableHeap(BufferPoolManager &bpm) : bpm_(bpm) {}

TableHeap::TableHeap(BufferPoolManager &bpm, Catalog &catalog, const std::string &table_name)
    : bpm_(bpm)
{
    const TableMetadata *metadata = catalog.get_table(table_name);
    if (metadata == nullptr)
    {
        throw std::invalid_argument("TableHeap table does not exist in catalog");
    }

    page_directory_id_ = metadata->page_directory_id;
    if (page_directory_id_ == INVALID_PAGE_ID)
    {
        page_directory_id_ = bpm_.fetch_next_page();
        Page *page = bpm_.fetch_page(page_directory_id_);
        if (page == nullptr)
        {
            throw std::runtime_error("Unable to initialize table page directory");
        }

        page->write<std::uint32_t>(0, TABLE_DIRECTORY_MAGIC);
        page->write<std::uint32_t>(sizeof(std::uint32_t), 0);
        bpm_.unpin_page(page_directory_id_);

        if (!catalog.set_page_directory_id(table_name, page_directory_id_))
        {
            throw std::runtime_error("Unable to persist table page directory ID");
        }
    }
    else
    {
        load_page_directory();
    }
}

void TableHeap::load_page_directory()
{
    Page *page = bpm_.fetch_page(page_directory_id_);
    if (page == nullptr)
    {
        throw std::runtime_error("Unable to fetch table page directory");
    }

    const auto magic = page->read<std::uint32_t>(0);
    const auto count = page->read<std::uint32_t>(sizeof(std::uint32_t));
    if (magic != TABLE_DIRECTORY_MAGIC || count > MAX_DIRECTORY_PAGES)
    {
        bpm_.unpin_page(page_directory_id_);
        throw std::runtime_error("Invalid table page directory");
    }

    std::vector<PageId> loaded_pages;
    loaded_pages.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i)
    {
        const PageId page_id = page->read<PageId>(
            DIRECTORY_HEADER_SIZE + i * sizeof(PageId));
        if (page_id == INVALID_PAGE_ID || page_id == page_directory_id_)
        {
            bpm_.unpin_page(page_directory_id_);
            throw std::runtime_error("Table page directory contains an invalid page ID");
        }
        loaded_pages.push_back(page_id);
    }

    bpm_.unpin_page(page_directory_id_);
    pages.swap(loaded_pages);
}

void TableHeap::persist_page_directory(const std::vector<PageId> &page_ids)
{
    if (page_ids.size() > MAX_DIRECTORY_PAGES)
    {
        throw std::length_error("Table page directory is full");
    }

    Page *page = bpm_.fetch_page(page_directory_id_);
    if (page == nullptr)
    {
        throw std::runtime_error("Unable to fetch table page directory");
    }

    page->write<std::uint32_t>(0, TABLE_DIRECTORY_MAGIC);
    page->write<std::uint32_t>(
        sizeof(std::uint32_t),
        static_cast<std::uint32_t>(page_ids.size()));

    for (std::size_t i = 0; i < page_ids.size(); ++i)
    {
        page->write<PageId>(
            DIRECTORY_HEADER_SIZE + i * sizeof(PageId),
            page_ids[i]);
    }

    bpm_.unpin_page(page_directory_id_);
}

bool TableHeap::add_index(BPlusTree &index, const Schema &schema, std::size_t column_index)
{
    if (column_index >= schema.column_count() ||
        schema.column(column_index).type() != TypeId::INTEGER ||
        !index.empty())
    {
        return false;
    }

    const auto existing = std::find_if(
        indexes_.begin(), indexes_.end(),
        [&index](const IndexInfo &info) { return info.index == &index; });

    if (existing != indexes_.end())
    {
        return false;
    }

    // Backfill tuples inserted before the index was registered.
    for (const RID &rid : scan())
    {
        Tuple tuple;
        if (!get_tuple(rid, tuple))
        {
            return false;
        }

        index.insert(tuple.get_value(schema, column_index).as_int(), rid);
    }

    indexes_.push_back(IndexInfo{&index, schema, column_index});
    return true;
}

RID TableHeap::insert_tuple(const Tuple &tuple)
{
    RID rid;

    // 1. Try existing pages
    for (PageId pid : pages)
    {
        Page *page = bpm_.fetch_page(pid);
        if (page == nullptr)
            continue;
        TablePage tp(page);

        if (tp.has_space(tuple.size()))
        {
            tp.insert_tuple(tuple, rid);
            bpm_.unpin_page(pid);

            for (const IndexInfo &info : indexes_)
            {
                const int key = tuple.get_value(info.schema, info.column_index).as_int();
                info.index->insert(key, rid);
            }

            return rid;
        }
        bpm_.unpin_page(pid);
    }

    // 2. No space --> allocate new page
    PageId new_pid = bpm_.fetch_next_page();
    Page *page = bpm_.fetch_page(new_pid);

    if (page == nullptr)
    {
        return RID();
    }

    TablePage tp(page);
    tp.init();

    if (!tp.insert_tuple(tuple, rid))
    {
        bpm_.unpin_page(new_pid);
        return RID();
    }

    bpm_.unpin_page(new_pid);

    if (page_directory_id_ != INVALID_PAGE_ID)
    {
        std::vector<PageId> updated_pages = pages;
        updated_pages.push_back(new_pid);
        persist_page_directory(updated_pages);
        pages.swap(updated_pages);
    }
    else
    {
        pages.push_back(new_pid);
    }

    for (const IndexInfo &info : indexes_)
    {
        const int key = tuple.get_value(info.schema, info.column_index).as_int();
        info.index->insert(key, rid);
    }

    return rid;
}

bool TableHeap::get_tuple(const RID &rid, Tuple &tuple)
{
    if (rid.page_id == INVALID_PAGE_ID)
    {
        return false;
    }

    Page *page = bpm_.fetch_page(rid.page_id);
    if (page == nullptr)
    {
        return false;
    }

    TablePage tp(page);
    bool success = tp.get_tuple(rid, tuple);
    bpm_.unpin_page(rid.page_id);
    return success;
}

std::vector<RID> TableHeap::scan()
{
    std::vector<RID> rids;

    for (PageId pid : pages)
    {
        Page *page = bpm_.fetch_page(pid);
        if (page == nullptr)
        {
            continue;
        }

        TablePage tp(page);
        const uint16_t count = tp.tuple_count();

        for (uint16_t slot = 0; slot < count; ++slot)
        {
            rids.emplace_back(pid, slot);
        }

        bpm_.unpin_page(pid);
    }

    return rids;
}
