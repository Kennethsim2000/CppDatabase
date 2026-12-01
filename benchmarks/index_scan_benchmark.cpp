#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <iostream>
#include <numeric>
#include <string>
#include <utility>
#include <vector>

#include "buffer_pool.h"
#include "compound_predicate.h"
#include "disk_manager.h"
#include "execution/index_scan_executor.h"
#include "execution/seq_scan_executor.h"
#include "predicate.h"
#include "schema.h"
#include "table_heap.h"
#include "tuple.h"
#include "value.h"

using namespace db;

namespace
{
    constexpr int kRowCount = 20000;
    constexpr int kWarmupRuns = 2;
    constexpr int kMeasuredRuns = 7;

    struct ScanResult
    {
        std::size_t rows = 0;
        std::uint64_t checksum = 0;
    };

    struct TimedResult
    {
        double microseconds;
        ScanResult result;
    };

    template <typename ExecutorFactory>
    TimedResult run_scan(ExecutorFactory make_executor)
    {
        auto executor = make_executor();
        Tuple tuple;
        RID rid;
        ScanResult result;

        const auto start = std::chrono::steady_clock::now();
        executor.init();

        while (executor.next(tuple, rid))
        {
            ++result.rows;
            result.checksum += static_cast<std::uint64_t>(
                tuple.get_value(Schema({Column("id", TypeId::INTEGER),
                                        Column("payload", TypeId::INTEGER)}), 0).as_int());
        }

        const auto end = std::chrono::steady_clock::now();
        const double elapsed =
            std::chrono::duration<double, std::micro>(end - start).count();

        return {elapsed, result};
    }

    double median(std::vector<double> samples)
    {
        std::sort(samples.begin(), samples.end());
        return samples[samples.size() / 2];
    }

    template <typename ExecutorFactory>
    double benchmark(ExecutorFactory make_executor, const ScanResult &expected)
    {
        for (int i = 0; i < kWarmupRuns; ++i)
        {
            const TimedResult warmup = run_scan(make_executor);
            if (warmup.result.rows != expected.rows ||
                warmup.result.checksum != expected.checksum)
            {
                throw std::runtime_error("Scan returned an unexpected result");
            }
        }

        std::vector<double> samples;
        samples.reserve(kMeasuredRuns);

        for (int i = 0; i < kMeasuredRuns; ++i)
        {
            const TimedResult measured = run_scan(make_executor);
            if (measured.result.rows != expected.rows ||
                measured.result.checksum != expected.checksum)
            {
                throw std::runtime_error("Scan returned an unexpected result");
            }
            samples.push_back(measured.microseconds);
        }

        return median(std::move(samples));
    }
}

int main()
{
    // Start with a clean file so old pages cannot affect this run.
    std::remove("index_scan_benchmark.db");

    DiskManager disk("index_scan_benchmark.db");
    BufferPoolManager bpm(disk, 256);
    TableHeap table(bpm);

    Schema schema({
        Column("id", TypeId::INTEGER),
        Column("payload", TypeId::INTEGER)});

    BPlusTree index;

    std::cout << "Preparing " << kRowCount << " rows..." << std::endl;
    for (int id = 0; id < kRowCount; ++id)
    {
        table.insert_tuple(Tuple(
            {Value::Integer(id), Value::Integer(id * 10)},
            schema));
    }

    if (!table.add_index(index, schema, 0))
    {
        std::cerr << "Failed to build the index" << std::endl;
        return 1;
    }

    std::cout << "\nIndex scan vs sequential scan (median of "
              << kMeasuredRuns << " runs; " << kWarmupRuns
              << " warmups)\n";
    std::cout << "Rows: " << kRowCount << "\n\n";
    std::cout << "Selectivity | Matches | Seq scan (us) | Index scan (us) | Speedup\n";
    std::cout << "------------|---------|---------------|-----------------|--------\n";

    for (int selectivity : {1, 10, 50})
    {
        const int match_count = kRowCount * selectivity / 100;
        const int lower_bound = (kRowCount - match_count) / 2;
        const int upper_bound = lower_bound + match_count - 1;

        Predicate lower("id", ComparisonType::GREATER_THAN_OR_EQUAL,
                        Value::Integer(lower_bound));
        Predicate upper("id", ComparisonType::LESS_THAN_OR_EQUAL,
                        Value::Integer(upper_bound));
        CompoundPredicate predicate(lower, LogicalOperator::AND, upper);

        const ScanResult expected{
            static_cast<std::size_t>(match_count),
            static_cast<std::uint64_t>(lower_bound + upper_bound) *
                static_cast<std::uint64_t>(match_count) / 2};

        const double sequential_us = benchmark(
            [&]() { return SeqScanExecutor(table, schema, predicate); },
            expected);

        const double index_us = benchmark(
            [&]() { return IndexScanExecutor(table, index, lower_bound, upper_bound); },
            expected);

        const double speedup = sequential_us / index_us;

        std::cout << selectivity << "%         | "
                  << match_count << "    | "
                  << sequential_us << "          | "
                  << index_us << "           | "
                  << speedup << "x\n";
    }

    return 0;
}
