#pragma once

#include <vector>

#include "executor.h"
#include "index/b_plus_tree.h"
#include "table_heap.h"
#include "tuple.h"
#include "rid.h"

namespace db
{

    class IndexScanExecutor : public Executor
    {
    public:
        // Equality lookup: return all tuples whose indexed key equals key.
        IndexScanExecutor(
            TableHeap &table_heap,
            const BPlusTree &index,
            int key);

        // Range lookup: return all tuples whose indexed keys are in [lower_bound, upper_bound].
        IndexScanExecutor(
            TableHeap &table_heap,
            const BPlusTree &index,
            int lower_bound,
            int upper_bound);

        void init() override;

        bool next(Tuple &tuple, RID &rid) override;

    private:
        TableHeap &table_heap_;
        const BPlusTree &index_;
        int lower_bound_;
        int upper_bound_;

        std::vector<RID> rids_;
        std::size_t next_rid_index_ = 0;
    };

}
