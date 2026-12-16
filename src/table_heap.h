#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "buffer_pool.h"
#include "table_page.h"
#include "tuple.h"
#include "rid.h"
#include "schema.h"

namespace db
{
    class BPlusTree;
    class Catalog;

    class TableHeap
    {
    public:
        explicit TableHeap(BufferPoolManager &bpm);
        TableHeap(BufferPoolManager &bpm, Catalog &catalog, const std::string &table_name);

        bool add_index(BPlusTree &index, const Schema &schema, std::size_t column_index);

        RID insert_tuple(const Tuple &tuple);
        bool get_tuple(const RID &rid, Tuple &tuple);
        std::vector<RID> scan();

    private:
        struct IndexInfo
        {
            BPlusTree *index;
            Schema schema;
            std::size_t column_index;
        };

        void load_page_directory();
        void persist_page_directory(const std::vector<PageId> &page_ids);

        BufferPoolManager &bpm_;
        PageId page_directory_id_ = INVALID_PAGE_ID;
        std::vector<PageId> pages;
        std::vector<IndexInfo> indexes_;
    };
}
