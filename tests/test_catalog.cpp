#include <gtest/gtest.h>

#include <cstdio>
#include <string>

#include "catalog.h"
#include "disk_manager.h"
#include "schema.h"

using namespace db;

namespace
{
    constexpr const char *CATALOG_TEST_FILE = "catalog_test.db";

    void remove_catalog_test_file()
    {
        std::remove(CATALOG_TEST_FILE);
    }

    Schema make_schema()
    {
        return Schema({
            Column("id", TypeId::INTEGER),
            Column("name", TypeId::VARCHAR),
            Column("active", TypeId::BOOLEAN),
            Column("balance", TypeId::BIGINT)});
    }
}

TEST(CatalogTest, CreatesAndLooksUpTable)
{
    remove_catalog_test_file();

    {
        DiskManager disk(CATALOG_TEST_FILE);
        Catalog catalog(disk);

        ASSERT_TRUE(catalog.create_table("users", make_schema()));

        const TableMetadata *table = catalog.get_table("users");
        ASSERT_NE(table, nullptr);
        EXPECT_EQ(table->name, "users");
        ASSERT_EQ(table->schema.column_count(), 4);
        EXPECT_EQ(table->schema.column(0).name(), "id");
        EXPECT_EQ(table->schema.column(0).type(), TypeId::INTEGER);
        EXPECT_EQ(table->schema.column(1).type(), TypeId::VARCHAR);
        EXPECT_EQ(table->schema.column(2).type(), TypeId::BOOLEAN);
        EXPECT_EQ(table->schema.column(3).type(), TypeId::BIGINT);
    }

    remove_catalog_test_file();
}

TEST(CatalogTest, TableDefinitionsSurviveReopen)
{
    remove_catalog_test_file();

    {
        DiskManager disk(CATALOG_TEST_FILE);
        Catalog catalog(disk);
        ASSERT_TRUE(catalog.create_table("users", make_schema()));
        ASSERT_TRUE(catalog.create_table(
            "orders",
            Schema({Column("order_id", TypeId::BIGINT)})));
    }

    {
        DiskManager disk(CATALOG_TEST_FILE);
        Catalog catalog(disk);

        const TableMetadata *users = catalog.get_table("users");
        ASSERT_NE(users, nullptr);
        ASSERT_EQ(users->schema.column_count(), 4);
        EXPECT_EQ(users->schema.column(1).name(), "name");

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

TEST(CatalogTest, RejectsDuplicateAndInvalidDefinitions)
{
    remove_catalog_test_file();

    {
        DiskManager disk(CATALOG_TEST_FILE);
        Catalog catalog(disk);

        const Schema schema = make_schema();
        ASSERT_TRUE(catalog.create_table("users", schema));

        EXPECT_FALSE(catalog.create_table("users", schema));
        EXPECT_FALSE(catalog.create_table("", schema));
        EXPECT_FALSE(catalog.create_table("empty", Schema({})));
        EXPECT_FALSE(catalog.create_table(
            "duplicate_columns",
            Schema({Column("id", TypeId::INTEGER), Column("id", TypeId::BIGINT)})));

        EXPECT_EQ(catalog.list_tables().size(), 1);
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
