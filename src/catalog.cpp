#include "catalog.h"

#include <unordered_set>

using namespace db;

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

    tables_.emplace(name, TableMetadata{name, schema});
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
