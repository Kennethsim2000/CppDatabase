#pragma once

#include <map>
#include <string>
#include <vector>

#include "schema.h"

namespace db
{
    struct TableMetadata
    {
        std::string name;
        Schema schema;
    };

    class Catalog
    {
    public:
        // Returns false when the table definition is invalid or the name exists.
        bool create_table(const std::string &name, const Schema &schema);

        const TableMetadata *get_table(const std::string &name) const;

        std::vector<std::string> list_tables() const;

    private:
        std::map<std::string, TableMetadata> tables_;
    };
}
