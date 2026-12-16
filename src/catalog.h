#pragma once

#include <map>
#include <string>
#include <vector>

#include "disk_manager.h"
#include "schema.h"

namespace db
{
    struct TableMetadata
    {
        std::string name;
        Schema schema;
        PageId page_directory_id = INVALID_PAGE_ID;
    };

    // Manages table definitions. The default constructor keeps the catalog
    // in memory; the DiskManager constructor loads and persists metadata.
    class Catalog
    {
    public:
        Catalog() = default;
        explicit Catalog(DiskManager &disk);

        // Returns false when the table definition is invalid or the name exists.
        bool create_table(const std::string &name, const Schema &schema);

        const TableMetadata *get_table(const std::string &name) const;

        bool set_page_directory_id(const std::string &name, PageId page_directory_id);

        std::vector<std::string> list_tables() const;

    private:
        using TableMap = std::map<std::string, TableMetadata>;

        void load();
        void persist(const TableMap &tables) const;

        DiskManager *disk_ = nullptr;
        TableMap tables_;
    };
}
