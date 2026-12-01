#include "execution/index_scan_executor.h"

#include <utility>

namespace db
{

    IndexScanExecutor::IndexScanExecutor(
        TableHeap &table_heap,
        const BPlusTree &index,
        int key)
        : IndexScanExecutor(table_heap, index, key, key)
    {
    }

    IndexScanExecutor::IndexScanExecutor(
        TableHeap &table_heap,
        const BPlusTree &index,
        int lower_bound,
        int upper_bound)
        : table_heap_(table_heap),
          index_(index),
          lower_bound_(lower_bound),
          upper_bound_(upper_bound)
    {
    }

    void IndexScanExecutor::init()
    {
        rids_.clear();

        std::vector<std::pair<int, RID>> entries;
        index_.search_range(lower_bound_, upper_bound_, entries);

        rids_.reserve(entries.size());
        for (const auto &entry : entries)
        {
            rids_.push_back(entry.second);
        }

        next_rid_index_ = 0;
    }

    bool IndexScanExecutor::next(Tuple &tuple, RID &rid)
    {
        while (next_rid_index_ < rids_.size())
        {
            RID current_rid = rids_[next_rid_index_++];

            Tuple current_tuple;

            if (!table_heap_.get_tuple(current_rid, current_tuple))
            {
                continue;
            }

            tuple = current_tuple;
            rid = current_rid;
            return true;
        }

        return false;
    }
}
