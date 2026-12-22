#include <gtest/gtest.h>

#include <cstdio>
#include <string>
#include <set>

#include "buffer_pool.h"
#include "catalog.h"
#include "disk_manager.h"
#include "schema.h"
#include "table_heap.h"
#include "tuple.h"
#include "value.h"
#include "index/b_plus_tree.h"

using namespace db;

class TableHeapTest : public ::testing::Test
{
protected:
    DiskManager disk_manager{"test.db"};
    BufferPoolManager bpm{disk_manager, 10};
    TableHeap table_heap{bpm};

    Schema schema{
        {Column("id", TypeId::INTEGER),
         Column("name", TypeId::VARCHAR),
         Column("active", TypeId::BOOLEAN),
         Column("balance", TypeId::BIGINT)}};
};

TEST_F(TableHeapTest, InsertAndRetrieveTuple)
{
    Tuple tuple({Value::Integer(42), Value::Varchar("Kenneth"),
                 Value::Boolean(true), Value::BigInt(1000)}, schema);
    RID rid = table_heap.insert_tuple(tuple);
    EXPECT_NE(rid.page_id, INVALID_PAGE_ID);
    EXPECT_EQ(rid.slot_num, 0);

    Tuple result;
    ASSERT_TRUE(table_heap.get_tuple(rid, result));
    EXPECT_EQ(result.size(), tuple.size());
    EXPECT_EQ(result.get_value(schema, 0).as_int(), 42);
    EXPECT_EQ(result.get_value(schema, 1).as_string(), "Kenneth");
    EXPECT_EQ(result.get_value(schema, 2).as_bool(), true);
    EXPECT_EQ(result.get_value(schema, 3).as_bigint(), 1000);
}

TEST_F(TableHeapTest, InsertManyTuples)
{
    constexpr int NUM_TUPLES = 100;
    std::vector<RID> rids;

    for (int i = 0; i < NUM_TUPLES; ++i)
    {
        Tuple tuple({Value::Integer(i), Value::Varchar("user"),
                     Value::Boolean(i % 2 == 0), Value::BigInt(i * 100)}, schema);
        rids.push_back(table_heap.insert_tuple(tuple));
    }

    ASSERT_EQ(rids.size(), NUM_TUPLES);
    for (int i = 0; i < NUM_TUPLES; ++i)
    {
        Tuple result;
        ASSERT_TRUE(table_heap.get_tuple(rids[i], result));
        EXPECT_EQ(result.get_value(schema, 0).as_int(), i);
        EXPECT_EQ(result.get_value(schema, 1).as_string(), "user");
        EXPECT_EQ(result.get_value(schema, 2).as_bool(), i % 2 == 0);
        EXPECT_EQ(result.get_value(schema, 3).as_bigint(), i * 100);
    }
}

TEST_F(TableHeapTest, InsertsAcrossMultiplePages)
{
    std::vector<RID> rids;
    constexpr int NUM_TUPLES = 100;

    for (int i = 0; i < NUM_TUPLES; ++i)
    {
        std::string name(200, 'a' + (i % 26));
        Tuple tuple({Value::Integer(i), Value::Varchar(name),
                     Value::Boolean(true), Value::BigInt(i)}, schema);
        rids.push_back(table_heap.insert_tuple(tuple));
    }

    bool found_multiple_pages = false;
    for (std::size_t i = 1; i < rids.size(); ++i)
    {
        if (rids[i].page_id != rids[0].page_id)
        {
            found_multiple_pages = true;
            break;
        }
    }
    EXPECT_TRUE(found_multiple_pages);

    for (int i = 0; i < NUM_TUPLES; ++i)
    {
        Tuple result;
        ASSERT_TRUE(table_heap.get_tuple(rids[i], result));
        EXPECT_EQ(result.get_value(schema, 0).as_int(), i);
    }
}

TEST_F(TableHeapTest, InvalidRIDReturnsFalse)
{
    RID invalid_rid(INVALID_PAGE_ID, 0);
    Tuple result;
    EXPECT_FALSE(table_heap.get_tuple(invalid_rid, result));
}

TEST_F(TableHeapTest, ScanSinglePage)
{
    for (int i = 0; i < 10; ++i)
    {
        Tuple tuple({Value::Integer(i), Value::Varchar("user"),
                     Value::Boolean(true), Value::BigInt(i * 100)}, schema);
        table_heap.insert_tuple(tuple);
    }

    const std::vector<RID> rids = table_heap.scan();
    ASSERT_EQ(rids.size(), 10);
    for (int i = 0; i < 10; ++i)
    {
        EXPECT_EQ(rids[i].slot_num, i);
    }
}

TEST_F(TableHeapTest, ScanReturnsValidRIDs)
{
    for (int i = 0; i < 10; ++i)
    {
        Tuple tuple({Value::Integer(i), Value::Varchar("user"),
                     Value::Boolean(i % 2 == 0), Value::BigInt(i * 100)}, schema);
        table_heap.insert_tuple(tuple);
    }

    const std::vector<RID> rids = table_heap.scan();
    ASSERT_EQ(rids.size(), 10);
    for (int i = 0; i < 10; ++i)
    {
        Tuple result;
        ASSERT_TRUE(table_heap.get_tuple(rids[i], result));
        EXPECT_EQ(result.get_value(schema, 0).as_int(), i);
        EXPECT_EQ(result.get_value(schema, 1).as_string(), "user");
        EXPECT_EQ(result.get_value(schema, 2).as_bool(), i % 2 == 0);
        EXPECT_EQ(result.get_value(schema, 3).as_bigint(), i * 100);
    }
}

TEST_F(TableHeapTest, ScanMultiplePages)
{
    std::string large_name(500, 'x');
    for (int i = 0; i < 100; ++i)
    {
        Tuple tuple({Value::Integer(i), Value::Varchar(large_name),
                     Value::Boolean(true), Value::BigInt(i * 100)}, schema);
        table_heap.insert_tuple(tuple);
    }

    const std::vector<RID> rids = table_heap.scan();
    ASSERT_EQ(rids.size(), 100);
    for (int i = 0; i < 100; ++i)
    {
        Tuple result;
        ASSERT_TRUE(table_heap.get_tuple(rids[i], result));
        EXPECT_EQ(result.get_value(schema, 0).as_int(), i);
    }
}

TEST_F(TableHeapTest, RegisteredIndexTracksExistingAndNewTuples)
{
    BPlusTree index;
    for (int id : {7, 3, 7})
    {
        Tuple tuple({Value::Integer(id), Value::Varchar("user"),
                     Value::Boolean(true), Value::BigInt(id * 100)}, schema);
        table_heap.insert_tuple(tuple);
    }

    ASSERT_TRUE(table_heap.add_index(index, schema, 0));
    std::vector<RID> results;
    ASSERT_TRUE(index.search_all(7, results));
    ASSERT_EQ(results.size(), 2);

    Tuple new_tuple({Value::Integer(7), Value::Varchar("new-user"),
                     Value::Boolean(false), Value::BigInt(700)}, schema);
    RID new_rid = table_heap.insert_tuple(new_tuple);

    ASSERT_TRUE(index.search_all(7, results));
    ASSERT_EQ(results.size(), 3);
    EXPECT_EQ(results.back().page_id, new_rid.page_id);
    EXPECT_EQ(results.back().slot_num, new_rid.slot_num);
    ASSERT_TRUE(index.search_all(3, results));
    ASSERT_EQ(results.size(), 1);
}

TEST_F(TableHeapTest, RejectsInvalidIndexDefinitions)
{
    BPlusTree index;
    EXPECT_FALSE(table_heap.add_index(index, schema, schema.column_count()));
    EXPECT_TRUE(index.empty());

    Schema non_integer_schema{{Column("name", TypeId::VARCHAR)}};
    BPlusTree varchar_index;
    EXPECT_FALSE(table_heap.add_index(varchar_index, non_integer_schema, 0));
    EXPECT_TRUE(varchar_index.empty());
}

TEST(TableHeapPersistenceTest, RestoresPageDirectoryAndRowsAfterReopen)
{
    constexpr const char *DB_FILE = "table_heap_persistence.db";
    std::remove(DB_FILE);
    const Schema schema({
        Column("id", TypeId::INTEGER),
        Column("name", TypeId::VARCHAR)});

    {
        DiskManager disk(DB_FILE);
        Catalog catalog(disk);
        ASSERT_TRUE(catalog.create_table("users", schema));

        BufferPoolManager bpm(disk, 10);
        TableHeap heap(bpm, catalog, "users");
        for (int i = 0; i < 40; ++i)
        {
            Tuple tuple({Value::Integer(i), Value::Varchar(std::string(200, 'x'))}, schema);
            ASSERT_NE(heap.insert_tuple(tuple).page_id, INVALID_PAGE_ID);
        }
        bpm.flush_all();
    }

    {
        DiskManager disk(DB_FILE);
        Catalog catalog(disk);
        ASSERT_NE(catalog.get_table("users"), nullptr);

        BufferPoolManager bpm(disk, 10);
        TableHeap heap(bpm, catalog, "users");
        const std::vector<RID> rids = heap.scan();
        ASSERT_EQ(rids.size(), 40);

        for (int i = 0; i < 40; ++i)
        {
            Tuple tuple;
            ASSERT_TRUE(heap.get_tuple(rids[i], tuple));
            EXPECT_EQ(tuple.get_value(schema, 0).as_int(), i);
        }
    }

    std::remove(DB_FILE);
}


TEST(TableHeapPersistenceTest, RestoresMultipleTablesIndependentlyAfterReopen)
{
    constexpr const char *DB_FILE = "multi_table_persistence.db";
    std::remove(DB_FILE);

    const Schema users_schema({
        Column("id", TypeId::INTEGER),
        Column("name", TypeId::VARCHAR)});
    const Schema orders_schema({
        Column("order_id", TypeId::BIGINT),
        Column("description", TypeId::VARCHAR)});

    constexpr int NUM_ROWS = 40;
    {
        DiskManager disk(DB_FILE);
        Catalog catalog(disk);
        ASSERT_TRUE(catalog.create_table("users", users_schema));
        ASSERT_TRUE(catalog.create_table("orders", orders_schema));

        BufferPoolManager bpm(disk, 10);
        TableHeap users(bpm, catalog, "users");
        TableHeap orders(bpm, catalog, "orders");

        for (int i = 0; i < NUM_ROWS; ++i)
        {
            Tuple user({Value::Integer(i), Value::Varchar(std::string(200, 'u'))},
                       users_schema);
            Tuple order({Value::BigInt(i + 1000),
                         Value::Varchar(std::string(200, 'o'))},
                        orders_schema);

            ASSERT_NE(users.insert_tuple(user).page_id, INVALID_PAGE_ID);
            ASSERT_NE(orders.insert_tuple(order).page_id, INVALID_PAGE_ID);
        }

        ASSERT_NE(catalog.get_table("users")->page_directory_id,
                  catalog.get_table("orders")->page_directory_id);
        bpm.flush_all();
    }

    {
        DiskManager disk(DB_FILE);
        Catalog catalog(disk);

        const TableMetadata *users_metadata = catalog.get_table("users");
        const TableMetadata *orders_metadata = catalog.get_table("orders");
        ASSERT_NE(users_metadata, nullptr);
        ASSERT_NE(orders_metadata, nullptr);
        EXPECT_EQ(users_metadata->schema.column(0).type(), TypeId::INTEGER);
        EXPECT_EQ(orders_metadata->schema.column(0).type(), TypeId::BIGINT);
        EXPECT_NE(users_metadata->page_directory_id,
                  orders_metadata->page_directory_id);

        BufferPoolManager bpm(disk, 10);
        TableHeap users(bpm, catalog, "users");
        TableHeap orders(bpm, catalog, "orders");

        const std::vector<RID> user_rids = users.scan();
        const std::vector<RID> order_rids = orders.scan();
        ASSERT_EQ(user_rids.size(), NUM_ROWS);
        ASSERT_EQ(order_rids.size(), NUM_ROWS);

        std::set<PageId> user_pages;
        std::set<PageId> order_pages;
        for (const RID &rid : user_rids)
        {
            user_pages.insert(rid.page_id);
        }
        for (const RID &rid : order_rids)
        {
            order_pages.insert(rid.page_id);
        }

        EXPECT_GT(user_pages.size(), 1);
        EXPECT_GT(order_pages.size(), 1);
        for (PageId page_id : user_pages)
        {
            EXPECT_EQ(order_pages.count(page_id), 0);
        }

        for (int i = 0; i < NUM_ROWS; ++i)
        {
            Tuple user;
            Tuple order;
            ASSERT_TRUE(users.get_tuple(user_rids[i], user));
            ASSERT_TRUE(orders.get_tuple(order_rids[i], order));
            EXPECT_EQ(user.get_value(users_schema, 0).as_int(), i);
            EXPECT_EQ(user.get_value(users_schema, 1).as_string(),
                      std::string(200, 'u'));
            EXPECT_EQ(order.get_value(orders_schema, 0).as_bigint(), i + 1000);
            EXPECT_EQ(order.get_value(orders_schema, 1).as_string(),
                      std::string(200, 'o'));
        }
    }

    std::remove(DB_FILE);
}
