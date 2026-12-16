#include "catalog.h"

#include <cstring>
#include <limits>
#include <stdexcept>
#include <unordered_set>
#include <utility>

using namespace db;

namespace
{
    constexpr PageId CATALOG_PAGE_ID = 0;
    constexpr std::uint32_t CATALOG_MAGIC = 0x43415431; // "CAT1"
    constexpr std::uint16_t CATALOG_VERSION = 2;

    void ensure_space(std::size_t offset, std::size_t bytes)
    {
        if (offset > PAGE_SIZE || bytes > PAGE_SIZE - offset)
        {
            throw std::length_error("Catalog metadata exceeds one database page");
        }
    }

    template <typename T>
    void write_value(Page &page, std::size_t &offset, const T &value)
    {
        ensure_space(offset, sizeof(T));
        std::memcpy(page.data() + offset, &value, sizeof(T));
        offset += sizeof(T);
    }

    template <typename T>
    T read_value(const Page &page, std::size_t &offset)
    {
        ensure_space(offset, sizeof(T));
        T value{};
        std::memcpy(&value, page.data() + offset, sizeof(T));
        offset += sizeof(T);
        return value;
    }

    void write_string(Page &page, std::size_t &offset, const std::string &value)
    {
        if (value.size() > std::numeric_limits<std::uint16_t>::max())
        {
            throw std::length_error("Catalog name is too long");
        }

        const auto length = static_cast<std::uint16_t>(value.size());
        write_value(page, offset, length);
        ensure_space(offset, length);
        std::memcpy(page.data() + offset, value.data(), length);
        offset += length;
    }

    std::string read_string(const Page &page, std::size_t &offset)
    {
        const auto length = read_value<std::uint16_t>(page, offset);
        ensure_space(offset, length);

        std::string value(
            reinterpret_cast<const char *>(page.data() + offset),
            length);
        offset += length;
        return value;
    }
}

Catalog::Catalog(DiskManager &disk) : disk_(&disk)
{
    load();
}

bool Catalog::create_table(const std::string &name, const Schema &schema)
{
    if (name.empty() || schema.column_count() == 0 || tables_.count(name) != 0)
    {
        return false;
    }

    std::unordered_set<std::string> column_names;
    for (std::size_t i = 0; i < schema.column_count(); ++i)
    {
        const std::string &column_name = schema.column(i).name();
        if (column_name.empty() || !column_names.insert(column_name).second)
        {
            return false;
        }
    }

    TableMap updated_tables = tables_;
    updated_tables.emplace(
        name,
        TableMetadata{name, schema, INVALID_PAGE_ID});

    if (disk_ != nullptr)
    {
        persist(updated_tables);
    }

    tables_.swap(updated_tables);
    return true;
}

bool Catalog::set_page_directory_id(const std::string &name, PageId page_directory_id)
{
    const auto it = tables_.find(name);
    if (it == tables_.end() || page_directory_id == INVALID_PAGE_ID)
    {
        return false;
    }

    TableMap updated_tables = tables_;
    updated_tables.at(name).page_directory_id = page_directory_id;
    if (disk_ != nullptr)
    {
        persist(updated_tables);
    }
    tables_.swap(updated_tables);
    return true;
}

const TableMetadata *Catalog::get_table(const std::string &name) const
{
    const auto it = tables_.find(name);
    return it == tables_.end() ? nullptr : &it->second;
}

std::vector<std::string> Catalog::list_tables() const
{
    std::vector<std::string> names;
    names.reserve(tables_.size());

    for (const auto &entry : tables_)
    {
        names.push_back(entry.first);
    }

    return names;
}

void Catalog::load()
{
    if (disk_->get_num_pages() == 0)
    {
        tables_.clear();
        persist(tables_);
        return;
    }

    Page page;
    page.setPageId(CATALOG_PAGE_ID);
    disk_->read_page(CATALOG_PAGE_ID, page);

    std::size_t offset = 0;
    const auto magic = read_value<std::uint32_t>(page, offset);
    const auto version = read_value<std::uint16_t>(page, offset);
    const auto table_count = read_value<std::uint16_t>(page, offset);

    if (magic != CATALOG_MAGIC || (version != 1 && version != CATALOG_VERSION))
    {
        throw std::runtime_error("Database file does not contain a supported catalog page");
    }

    const PageId num_pages = disk_->get_num_pages();
    TableMap loaded_tables;
    for (std::uint16_t table_index = 0; table_index < table_count; ++table_index)
    {
        const std::string table_name = read_string(page, offset);
        const PageId directory_page_id =
            version >= 2 ? read_value<PageId>(page, offset) : INVALID_PAGE_ID;
        const auto column_count = read_value<std::uint16_t>(page, offset);

        if (table_name.empty() ||
            (directory_page_id != INVALID_PAGE_ID &&
             (directory_page_id <= CATALOG_PAGE_ID || directory_page_id >= num_pages)) ||
            column_count == 0 ||
            loaded_tables.count(table_name) != 0)
        {
            throw std::runtime_error("Database catalog contains an invalid table definition");
        }

        std::vector<Column> columns;
        columns.reserve(column_count);
        std::unordered_set<std::string> column_names;

        for (std::uint16_t column_index = 0; column_index < column_count; ++column_index)
        {
            const std::string column_name = read_string(page, offset);
            const auto raw_type = read_value<std::uint8_t>(page, offset);

            if (column_name.empty() ||
                raw_type > static_cast<std::uint8_t>(TypeId::VARCHAR) ||
                !column_names.insert(column_name).second)
            {
                throw std::runtime_error("Database catalog contains an invalid column definition");
            }

            columns.emplace_back(column_name, static_cast<TypeId>(raw_type));
        }

        loaded_tables.emplace(
            table_name,
            TableMetadata{table_name, Schema(std::move(columns)), directory_page_id});
    }

    tables_.swap(loaded_tables);
}

void Catalog::persist(const TableMap &tables) const
{
    if (tables.size() > std::numeric_limits<std::uint16_t>::max())
    {
        throw std::length_error("Too many tables in database catalog");
    }

    Page page;
    page.setPageId(CATALOG_PAGE_ID);
    std::memset(page.data(), 0, PAGE_SIZE);

    std::size_t offset = 0;
    write_value(page, offset, CATALOG_MAGIC);
    write_value(page, offset, CATALOG_VERSION);
    write_value(page, offset, static_cast<std::uint16_t>(tables.size()));

    for (const auto &entry : tables)
    {
        const TableMetadata &table = entry.second;
        if (table.schema.column_count() > std::numeric_limits<std::uint16_t>::max())
        {
            throw std::length_error("Too many columns in table schema");
        }

        write_string(page, offset, table.name);
        write_value(page, offset, table.page_directory_id);
        write_value(page, offset, static_cast<std::uint16_t>(table.schema.column_count()));

        for (std::size_t i = 0; i < table.schema.column_count(); ++i)
        {
            const Column &column = table.schema.column(i);
            write_string(page, offset, column.name());
            write_value(page, offset, static_cast<std::uint8_t>(column.type()));
        }
    }

    disk_->write_page(page);
}
