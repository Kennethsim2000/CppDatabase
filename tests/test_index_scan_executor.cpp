#include <gtest/gtest.h>

#include "execution/index_scan_executor.h"
#include "execution/projection_executor.h"
#include "buffer_pool.h"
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
