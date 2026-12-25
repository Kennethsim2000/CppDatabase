#pragma once

#include <string>

#include "buffer_pool.h"
#include "catalog.h"

namespace db
{
    // Executes the small command language exposed by the database CLI.
    class CommandProcessor
    {
    public:
        CommandProcessor(
            DiskManager &disk,
            BufferPoolManager &bpm,
            Catalog &catalog);

        // Returns the command result. Invalid commands throw std::invalid_argument.
        std::string execute(const std::string &command);

    private:
        std::string execute_create_table(const std::string &command);
        std::string execute_insert(const std::string &command);
        std::string execute_select(const std::string &command);

        DiskManager &disk_;
        BufferPoolManager &bpm_;
        Catalog &catalog_;
    };
}
