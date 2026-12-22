#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "compound_predicate.h"
#include "predicate.h"
#include "execution/seq_scan_executor.h"

#include "execution/index_scan_executor.h"
#include "execution/projection_executor.h"
#include "buffer_pool.h"
#include "catalog.h"
#include "disk_manager.h"
#include "table_heap.h"
#include "tuple.h"
#include "schema.h"
#include "column.h"
#include "value.h"

using namespace db;

class IndexScanExecutorTest : public ::testing::Test
{
protected:
    DiskManager disk{"test_index_scan.db"};
    BufferPoolManager bpm{disk, 10};
    TableHeap table{bpm};

    Schema schema{
        std::vector<Column>{
            Column("id", TypeId::INTEGER),
            Column("age", TypeId::INTEGER)}};

    BPlusTree index;

    RID insert_user(int id, int age)
    {
        Tuple tuple(
            {Value::Integer(id),
             Value::Integer(age)},
            schema);

        RID rid = table.insert_tuple(tuple);
        EXPECT_TRUE(index.insert(id, rid));

        return rid;
    }
};

TEST_F(IndexScanExecutorTest, FindsMatchingTuple)
{
    insert_user(1, 25);
    insert_user(2, 30);
    insert_user(3, 22);

    IndexScanExecutor executor(table, index, 2);
    executor.init();

    Tuple result;
    RID rid;

    ASSERT_TRUE(executor.next(result, rid));

    EXPECT_EQ(result.get_value(schema, 0).as_int(), 2);
    EXPECT_EQ(result.get_value(schema, 1).as_int(), 30);
}

TEST_F(IndexScanExecutorTest, MissingKeyReturnsFalse)
{
    insert_user(1, 25);
    insert_user(3, 22);

    IndexScanExecutor executor(table, index, 2);
    executor.init();

    Tuple result;
    RID rid;

    EXPECT_FALSE(executor.next(result, rid));
}

TEST_F(IndexScanExecutorTest, ReturnsFalseAfterFirstResult)
{
    insert_user(10, 25);
    insert_user(20, 30);

    IndexScanExecutor executor(table, index, 10);
    executor.init();

    Tuple result;
    RID rid;

    ASSERT_TRUE(executor.next(result, rid));
    EXPECT_EQ(result.get_value(schema, 0).as_int(), 10);

    EXPECT_FALSE(executor.next(result, rid));
}

TEST_F(IndexScanExecutorTest, ReturnsAllTuplesForDuplicateKey)
{
    insert_user(7, 25);

    Tuple duplicate(
        {Value::Integer(7),
         Value::Integer(30)},
        schema);
    RID duplicate_rid = table.insert_tuple(duplicate);
    EXPECT_FALSE(index.insert(7, duplicate_rid));

    IndexScanExecutor executor(table, index, 7);
    executor.init();

    Tuple result;
    RID rid;

    ASSERT_TRUE(executor.next(result, rid));
    EXPECT_EQ(result.get_value(schema, 1).as_int(), 25);

    ASSERT_TRUE(executor.next(result, rid));
    EXPECT_EQ(result.get_value(schema, 1).as_int(), 30);

    EXPECT_FALSE(executor.next(result, rid));
}

TEST_F(IndexScanExecutorTest, CanBeComposedWithProjectionExecutor)
{
    insert_user(1, 25);
    insert_user(2, 30);

    IndexScanExecutor index_scan(table, index, 2);
    ProjectionExecutor projection(index_scan, schema, {"age"});
    projection.init();

    Tuple result;
    RID rid;

    ASSERT_TRUE(projection.next(result, rid));
    EXPECT_EQ(result.get_value(projection.output_schema(), 0).as_int(), 30);
    EXPECT_FALSE(projection.next(result, rid));
}

TEST_F(IndexScanExecutorTest, InitResetsExecutor)
{
    insert_user(42, 28);

    IndexScanExecutor executor(table, index, 42);
    executor.init();

    Tuple result;
    RID rid;

    ASSERT_TRUE(executor.next(result, rid));
    EXPECT_EQ(result.get_value(schema, 0).as_int(), 42);

    EXPECT_FALSE(executor.next(result, rid));

    executor.init();

    ASSERT_TRUE(executor.next(result, rid));
    EXPECT_EQ(result.get_value(schema, 0).as_int(), 42);
}

TEST_F(IndexScanExecutorTest, RangeScanReturnsMatchingTuplesInKeyOrder)
{
    for (int key = 0; key < 20; ++key)
    {
        insert_user(key, key * 10);
    }

    IndexScanExecutor executor(table, index, 5, 12);
    executor.init();

    Tuple result;
    RID rid;

    for (int key = 5; key <= 12; ++key)
    {
        ASSERT_TRUE(executor.next(result, rid));
        EXPECT_EQ(result.get_value(schema, 0).as_int(), key);
        EXPECT_EQ(result.get_value(schema, 1).as_int(), key * 10);
    }

    EXPECT_FALSE(executor.next(result, rid));
}

TEST_F(IndexScanExecutorTest, RangeScanIncludesAllTuplesForDuplicateKeys)
{
    insert_user(7, 25);

    Tuple duplicate(
        {Value::Integer(7),
         Value::Integer(30)},
        schema);
    RID duplicate_rid = table.insert_tuple(duplicate);
    EXPECT_FALSE(index.insert(7, duplicate_rid));

    insert_user(8, 35);

    IndexScanExecutor executor(table, index, 7, 8);
    executor.init();

    Tuple result;
    RID rid;

    ASSERT_TRUE(executor.next(result, rid));
    EXPECT_EQ(result.get_value(schema, 0).as_int(), 7);
    EXPECT_EQ(result.get_value(schema, 1).as_int(), 25);

    ASSERT_TRUE(executor.next(result, rid));
    EXPECT_EQ(result.get_value(schema, 0).as_int(), 7);
    EXPECT_EQ(result.get_value(schema, 1).as_int(), 30);

    ASSERT_TRUE(executor.next(result, rid));
    EXPECT_EQ(result.get_value(schema, 0).as_int(), 8);

    EXPECT_FALSE(executor.next(result, rid));
}

TEST_F(IndexScanExecutorTest, RangeScanReturnsNoTuplesForEmptyOrInvalidRange)
{
    insert_user(5, 25);
    insert_user(10, 30);

    IndexScanExecutor no_match(table, index, 6, 9);
    no_match.init();

    Tuple result;
    RID rid;
    EXPECT_FALSE(no_match.next(result, rid));

    IndexScanExecutor invalid_range(table, index, 10, 5);
    invalid_range.init();
    EXPECT_FALSE(invalid_range.next(result, rid));
}



TEST_F(IndexScanExecutorTest, IndexScansMatchSequentialScans)
{
    // Build the index after inserting rows to exercise backfilling.
    for (int id = 0; id < 45; ++id)
    {
        table.insert_tuple(
            Tuple(
                {Value::Integer(id / 3),
                 Value::Integer(id)},
                schema));
    }

    ASSERT_TRUE(table.add_index(index, schema, 0));

    // Inserts after registration must also be reflected in the index.
    table.insert_tuple(
        Tuple(
            {Value::Integer(9),
             Value::Integer(100)},
            schema));
    table.insert_tuple(
        Tuple(
            {Value::Integer(15),
             Value::Integer(101)},
            schema));

    auto collect = [&](Executor &executor)
    {
        executor.init();

        std::vector<std::pair<int, int>> rows;
        Tuple result;
        RID rid;

        while (executor.next(result, rid))
        {
            rows.emplace_back(
                result.get_value(schema, 0).as_int(),
                result.get_value(schema, 1).as_int());
        }

        std::sort(rows.begin(), rows.end());
        return rows;
    };

    // Compare an inclusive index range with the equivalent sequential predicate.
    Predicate lower_bound(
        "id",
        ComparisonType::GREATER_THAN_OR_EQUAL,
        Value::Integer(4));
    Predicate upper_bound(
        "id",
        ComparisonType::LESS_THAN_OR_EQUAL,
        Value::Integer(10));
    CompoundPredicate range_predicate(
        lower_bound,
        LogicalOperator::AND,
        upper_bound);

    IndexScanExecutor index_range(table, index, 4, 10);
    SeqScanExecutor sequential_range(table, schema, range_predicate);

    EXPECT_EQ(collect(index_range), collect(sequential_range));

    // A point lookup is the single-key case of the same comparison.
    Predicate point_predicate(
        "id",
        ComparisonType::EQUAL,
        Value::Integer(9));

    IndexScanExecutor index_point(table, index, 9);
    SeqScanExecutor sequential_point(table, schema, point_predicate);

    EXPECT_EQ(collect(index_point), collect(sequential_point));

    // Both execution paths must return no rows when the range has no matches.
    IndexScanExecutor index_empty(table, index, 100, 110);
    Predicate empty_predicate(
        "id",
        ComparisonType::GREATER_THAN_OR_EQUAL,
        Value::Integer(100));
    SeqScanExecutor sequential_empty(table, schema, empty_predicate);

    EXPECT_EQ(collect(index_empty), collect(sequential_empty));
    EXPECT_TRUE(collect(index_empty).empty());
}


TEST(IndexScanPersistenceTest, RebuildsIndexAndMatchesSequentialScanAfterReopen)
{
    constexpr const char *DB_FILE = "index_rebuild_after_reopen.db";
    std::remove(DB_FILE);

    const Schema schema({
        Column("id", TypeId::INTEGER),
        Column("payload", TypeId::VARCHAR)});

    constexpr int NUM_ROWS = 60;
    {
        DiskManager disk(DB_FILE);
        Catalog catalog(disk);
        ASSERT_TRUE(catalog.create_table("records", schema));

        BufferPoolManager bpm(disk, 10);
        TableHeap table(bpm, catalog, "records");

        for (int i = 0; i < NUM_ROWS; ++i)
        {
            Tuple tuple(
                {Value::Integer(i / 4),
                 Value::Varchar(std::string(200, 'x'))},
                schema);
            ASSERT_NE(table.insert_tuple(tuple).page_id, INVALID_PAGE_ID);
        }

        bpm.flush_all();
    }

    {
        DiskManager disk(DB_FILE);
        Catalog catalog(disk);
        BufferPoolManager bpm(disk, 10);
        TableHeap table(bpm, catalog, "records");

        // Index pages are not persisted; rebuild the index from table records.
        BPlusTree index;
        ASSERT_TRUE(table.add_index(index, schema, 0));

        auto collect = [&](Executor &executor)
        {
            executor.init();

            std::vector<std::pair<int, std::string>> rows;
            Tuple result;
            RID rid;

            while (executor.next(result, rid))
            {
                rows.emplace_back(
                    result.get_value(schema, 0).as_int(),
                    result.get_value(schema, 1).as_string());
            }

            std::sort(rows.begin(), rows.end());
            return rows;
        };

        Predicate point_predicate(
            "id",
            ComparisonType::EQUAL,
            Value::Integer(7));
        IndexScanExecutor index_point(table, index, 7);
        SeqScanExecutor sequential_point(table, schema, point_predicate);
        EXPECT_EQ(collect(index_point), collect(sequential_point));

        Predicate lower_bound(
            "id",
            ComparisonType::GREATER_THAN_OR_EQUAL,
            Value::Integer(5));
        Predicate upper_bound(
            "id",
            ComparisonType::LESS_THAN_OR_EQUAL,
            Value::Integer(9));
        CompoundPredicate range_predicate(
            lower_bound,
            LogicalOperator::AND,
            upper_bound);

        IndexScanExecutor index_range(table, index, 5, 9);
        SeqScanExecutor sequential_range(table, schema, range_predicate);
        EXPECT_EQ(collect(index_range), collect(sequential_range));
    }

    std::remove(DB_FILE);
}
