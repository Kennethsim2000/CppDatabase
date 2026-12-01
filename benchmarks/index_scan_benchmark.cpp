#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

#include "buffer_pool.h"
#include "compound_predicate.h"
#include "disk_manager.h"
#include "execution/index_scan_executor.h"
#include "execution/seq_scan_executor.h"
#include "index/b_plus_tree.h"
#include "predicate.h"
#include "schema.h"
#include "table_heap.h"
#include "tuple.h"
#include "value.h"

namespace
{
    using Clock = std::chrono::steady_clock;

    constexpr int kRowCount = 30000;
    constexpr int kRangeWidth = 300;
    constexpr int kLowerBound = 15000;
    constexpr int kWarmupRuns = 2;
    constexpr int kMeasuredRuns = 7;
    constexpr const char *kDatabaseFile = "index_scan_benchmark.db";

    struct ScanResult
    {
        std::size_t row_count = 0;
        std::int64_t checksum = 0;
    };

    ScanResult run_index_scan(
        db::TableHeap &table,
        const db::BPlusTree &index,
        const db::Schema &schema)
    {
        db::IndexScanExecutor executor(
            table,
            index,
            kLowerBound,
            kLowerBound + kRangeWidth - 1);
        executor.init();

        ScanResult result;
        db::Tuple tuple;
        db::RID rid;

        while (executor.next(tuple, rid))
        {
            ++result.row_count;
            result.checksum += tuple.get_value(schema, 0).as_int();
        }

        return result;
    }

    ScanResult run_sequential_scan(
        db::TableHeap &table,
        const db::Schema &schema,
        const db::Expression &predicate)
    {
        db::SeqScanExecutor executor(table, schema, predicate);
        executor.init();

        ScanResult result;
        db::Tuple tuple;
        db::RID rid;

        while (executor.next(tuple, rid))
        {
            ++result.row_count;
            result.checksum += tuple.get_value(schema, 0).as_int();
        }

        return result;
    }

    template <typename Scan>
    std::pair<std::vector<double>, ScanResult> measure(Scan scan)
    {
        std::vector<double> timings;
        ScanResult result;

        for (int run = 0; run < kWarmupRuns + kMeasuredRuns; ++run)
        {
            const auto start = Clock::now();
            result = scan();
            const auto finish = Clock::now();

            if (run >= kWarmupRuns)
            {
                const std::chrono::duration<double, std::micro> elapsed =
                    finish - start;
                timings.push_back(elapsed.count());
            }
        }

        return {timings, result};
    }

    double median(std::vector<double> values)
    {
        std::sort(values.begin(), values.end());
        return values[values.size() / 2];
    }
}

int main()
{
    // Start with a clean benchmark file so previous runs cannot affect page IDs.
    std::remove(kDatabaseFile);

    db::DiskManager disk(kDatabaseFile);
    db::BufferPoolManager buffer_pool(disk, 2048);
    db::TableHeap table(buffer_pool);

    const db::Schema schema({
        db::Column("id", db::TypeId::INTEGER),
        db::Column("payload", db::TypeId::VARCHAR)});

    db::BPlusTree index;
    if (!table.add_index(index, schema, 0))
    {
        std::cerr << "Failed to register the INTEGER index.\n";
        return 1;
    }

    const std::string payload(128, 'x');
    for (int id = 0; id < kRowCount; ++id)
    {
        table.insert_tuple(db::Tuple(
            {db::Value::Integer(id), db::Value::Varchar(payload)},
            schema));
    }

    const db::Predicate lower(
        "id",
        db::ComparisonType::GREATER_THAN_OR_EQUAL,
        db::Value::Integer(kLowerBound));
    const db::Predicate upper(
        "id",
        db::ComparisonType::LESS_THAN_OR_EQUAL,
        db::Value::Integer(kLowerBound + kRangeWidth - 1));
    const db::CompoundPredicate range_predicate(
        lower,
        db::LogicalOperator::AND,
        upper);

    auto index_measurement = measure([&]() {
        return run_index_scan(table, index, schema);
    });
    auto sequential_measurement = measure([&]() {
        return run_sequential_scan(table, schema, range_predicate);
    });

    const ScanResult &index_result = index_measurement.second;
    const ScanResult &sequential_result = sequential_measurement.second;

    if (index_result.row_count != sequential_result.row_count ||
        index_result.checksum != sequential_result.checksum)
    {
        std::cerr << "Index and sequential scans returned different results.\n";
        return 1;
    }

    const double index_median = median(index_measurement.first);
    const double sequential_median = median(sequential_measurement.first);

    std::cout << "Index scan vs sequential scan benchmark\n"
              << "Rows in table: " << kRowCount << '\n'
              << "Rows matched: " << index_result.row_count << '\n'
              << "Selectivity: "
              << std::fixed << std::setprecision(2)
              << (100.0 * index_result.row_count / kRowCount) << "%\n"
              << "Measured runs: " << kMeasuredRuns
              << " (after " << kWarmupRuns << " warm-ups)\n"
              << "Median index scan: " << index_median << " us\n"
              << "Median sequential scan: " << sequential_median << " us\n"
              << "Sequential / index speedup: "
              << (sequential_median / index_median) << "x\n";

    return 0;
}
