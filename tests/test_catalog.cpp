#include <gtest/gtest.h>

#include <cstdio>
#include <stdexcept>
#include <string>

#include "buffer_pool.h"
#include "catalog.h"
#include "disk_manager.h"

using namespace db;

namespace
{
    constexpr const char *CATALOG_TEST_FILE = "catalog_test.db";

    void remove_catalog_test_file()
    {
        std::remove(CATALOG_TEST_FILE);
    }

    Schema make_users_schema()
    {
        return Schema({
            Column("id", TypeId::INTEGER),
            Column("name", TypeId::VARCHAR),
            Column("active", TypeId::BOOLEAN)});
    }
}

TEST(CatalogTest, CreatesAndLooksUpTable)
{
    Catalog catalog;

    ASSERT_TRUE(catalog.create_table("users", make_users_schema()));

    const TableMetadata *table = catalog.get_table("users");
    ASSERT_NE(table, nullptr);
    EXPECT_EQ(table->name, "users");
    ASSERT_EQ(table->schema.column_count(), 3);
    EXPECT_EQ(table->schema.column(0).name(), "id");
    EXPECT_EQ(table->schema.column(0).type(), TypeId::INTEGER);
    EXPECT_EQ(table->schema.column(1).name(), "name");
    EXPECT_EQ(table->schema.column(1).type(), TypeId::VARCHAR);
}

TEST(CatalogTest, ReturnsNullForUnknownTable)
{
    Catalog catalog;

    EXPECT_EQ(catalog.get_table("missing"), nullptr);
}

TEST(CatalogTest, RejectsDuplicateAndInvalidDefinitions)
{
    Catalog catalog;
    const Schema schema = make_users_schema();

    ASSERT_TRUE(catalog.create_table("users", schema));

    EXPECT_FALSE(catalog.create_table("users", schema));
    EXPECT_FALSE(catalog.create_table("", schema));
    EXPECT_FALSE(catalog.create_table("empty", Schema({})));
    EXPECT_FALSE(catalog.create_table(
        "empty_column_name",
        Schema({Column("", TypeId::INTEGER)})));
    EXPECT_FALSE(catalog.create_table(
        "duplicate_columns",
        Schema({Column("id", TypeId::INTEGER), Column("id", TypeId::BIGINT)})));

    EXPECT_EQ(catalog.list_tables().size(), 1);
}

TEST(CatalogTest, ListsTablesInNameOrder)
{
    Catalog catalog;

    ASSERT_TRUE(catalog.create_table("users", make_users_schema()));
    ASSERT_TRUE(catalog.create_table(
        "orders",
        Schema({Column("order_id", TypeId::BIGINT)})));

    const std::vector<std::string> names = catalog.list_tables();

    ASSERT_EQ(names.size(), 2);
    EXPECT_EQ(names[0], "orders");
    EXPECT_EQ(names[1], "users");
}

TEST(CatalogTest, TableDefinitionsSurviveDatabaseReopen)
{
    remove_catalog_test_file();

    {
        DiskManager disk(CATALOG_TEST_FILE);
        Catalog catalog(disk);

        ASSERT_TRUE(catalog.create_table("users", make_users_schema()));
        ASSERT_TRUE(catalog.create_table(
            "orders",
            Schema({Column("order_id", TypeId::BIGINT)})));
    }

    {
        DiskManager disk(CATALOG_TEST_FILE);
        Catalog catalog(disk);

        const TableMetadata *users = catalog.get_table("users");
        ASSERT_NE(users, nullptr);
        ASSERT_EQ(users->schema.column_count(), 3);
        EXPECT_EQ(users->schema.column(1).name(), "name");
        EXPECT_EQ(users->schema.column(2).type(), TypeId::BOOLEAN);

        const TableMetadata *orders = catalog.get_table("orders");
        ASSERT_NE(orders, nullptr);
        ASSERT_EQ(orders->schema.column_count(), 1);
        EXPECT_EQ(orders->schema.column(0).type(), TypeId::BIGINT);

        const auto names = catalog.list_tables();
        ASSERT_EQ(names.size(), 2);
        EXPECT_EQ(names[0], "orders");
        EXPECT_EQ(names[1], "users");
    }

    remove_catalog_test_file();
}

TEST(CatalogTest, ReservesCatalogPageBeforeBufferPoolAllocations)
{
    remove_catalog_test_file();

    {
        DiskManager disk(CATALOG_TEST_FILE);
        Catalog catalog(disk);
        BufferPoolManager buffer_pool(disk, 4);

        EXPECT_EQ(buffer_pool.fetch_next_page(), 1);
    }

    remove_catalog_test_file();
}

TEST(CatalogTest, OversizedDefinitionDoesNotEnterCatalog)
{
    remove_catalog_test_file();

    {
        DiskManager disk(CATALOG_TEST_FILE);
        Catalog catalog(disk);

        const std::string long_name(4090, 't');
        EXPECT_THROW(
            catalog.create_table(
                long_name,
                Schema({Column("id", TypeId::INTEGER)})),
            std::length_error);
        EXPECT_EQ(catalog.get_table(long_name), nullptr);
    }

    remove_catalog_test_file();
}

TEST(CatalogTest, RejectsFilesWithoutCatalogHeader)
{
    remove_catalog_test_file();

    {
        DiskManager disk(CATALOG_TEST_FILE);
        Page page;
        page.setPageId(0);
        page.write<int>(0, 12345);
        disk.write_page(page);
    }

    {
        DiskManager disk(CATALOG_TEST_FILE);
        EXPECT_THROW(Catalog catalog(disk), std::runtime_error);
    }

    remove_catalog_test_file();
}
