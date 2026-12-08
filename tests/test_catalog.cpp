#include <gtest/gtest.h>

#include "catalog.h"

using namespace db;

namespace
{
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
