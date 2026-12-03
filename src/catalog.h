#pragma once

#include <map>
#include <string>
#include <vector>

#include "disk_manager.h"
#include "schema.h"

namespace db
{

    // Persistent metadata describing a table. The table's page directory is
    // connected to this metadata in a follow-up storage integration step.
    struct TableMetadata
    {
        std::string name;
        Schema schema;
    };

    // Stores table names and schemas in the database's reserved catalog page.
    // Page 0 is reserved for catalog metadata; data-page allocation therefore
    // starts after it.
    class Catalog
    {
    public:
        explicit Catalog(DiskManager &disk);

        // Returns false for an empty name, empty schema, or an existing table.
        bool create_table(const std::string &name, const Schema &schema);

        const TableMetadata *get_table(const std::string &name) const;

        std::vector<std::string> list_tables() const;

    private:
        using TableMap = std::map<std::string, TableMetadata>;

        void load();
        void persist(const TableMap &tables) const;

        DiskManager &disk_;
        TableMap tables_;
    };

} // namespace db
