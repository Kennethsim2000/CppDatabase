#include <gtest/gtest.h>

#include <cstdio>
#include <string>

#include "buffer_pool.h"
#include "catalog.h"
#include "command_processor.h"
#include "disk_manager.h"

using namespace db;

TEST(CommandProcessorTest, CreatesInsertsAndSelectsRowsAcrossTablesAndRestart)
{
    constexpr const char *DB_FILE = "command_processor_test.db";
    std::remove(DB_FILE);

    {
        DiskManager disk(DB_FILE);
        Catalog catalog(disk);
        BufferPoolManager bpm(disk, 10);
        CommandProcessor commands(disk, bpm, catalog);

        EXPECT_EQ(commands.execute(
            "CREATE TABLE users (id INTEGER, name VARCHAR, active BOOLEAN)"), "OK");
        EXPECT_EQ(commands.execute(
            "CREATE TABLE orders (order_id BIGINT, description VARCHAR)"), "OK");

        EXPECT_EQ(commands.execute(
            "INSERT INTO users VALUES (1, 'Kenneth', TRUE)"), "OK");
        EXPECT_EQ(commands.execute(
            "INSERT INTO users VALUES (2, 'Alice', FALSE)"), "OK");
        EXPECT_EQ(commands.execute(
            "INSERT INTO orders VALUES (9000000000, 'First order')"), "OK");

        EXPECT_EQ(commands.execute("SELECT * FROM users"),
                  "1 | Kenneth | TRUE\n2 | Alice | FALSE\n");
        EXPECT_EQ(commands.execute("SELECT * FROM orders"),
                  "9000000000 | First order\n");
        bpm.flush_all();
    }

    {
        DiskManager disk(DB_FILE);
        Catalog catalog(disk);
        BufferPoolManager bpm(disk, 10);
        CommandProcessor commands(disk, bpm, catalog);

        EXPECT_EQ(commands.execute("SELECT * FROM users"),
                  "1 | Kenneth | TRUE\n2 | Alice | FALSE\n");
        EXPECT_EQ(commands.execute("SELECT * FROM orders"),
                  "9000000000 | First order\n");
    }

    std::remove(DB_FILE);
}

TEST(CommandProcessorTest, RejectsInvalidCommandsAndValues)
{
    constexpr const char *DB_FILE = "command_processor_invalid_test.db";
    std::remove(DB_FILE);

    {
        DiskManager disk(DB_FILE);
        Catalog catalog(disk);
        BufferPoolManager bpm(disk, 10);
        CommandProcessor commands(disk, bpm, catalog);

        EXPECT_THROW(commands.execute("CREATE TABLE broken"), std::invalid_argument);
        EXPECT_THROW(commands.execute("INSERT INTO missing VALUES (1)"), std::invalid_argument);
        EXPECT_THROW(commands.execute("SELECT * FROM missing"), std::invalid_argument);

        ASSERT_EQ(commands.execute("CREATE TABLE users (id INTEGER)"), "OK");
        EXPECT_THROW(
            commands.execute("INSERT INTO users VALUES ('not an integer')"),
            std::invalid_argument);
    }

    std::remove(DB_FILE);
}
