#include <iostream>
#include <string>

#include "buffer_pool.h"
#include "catalog.h"
#include "command_processor.h"
#include "disk_manager.h"

using namespace db;

int main(int argc, char **argv)
{
    const std::string database_file = argc > 1 ? argv[1] : "database.db";

    try
    {
        DiskManager disk(database_file);
        Catalog catalog(disk);
        BufferPoolManager bpm(disk, 10);
        CommandProcessor processor(disk, bpm, catalog);

        std::cout << "CppDatabase. Enter EXIT to quit.\n";
        std::string command;
        while (std::cout << "db> " && std::getline(std::cin, command))
        {
            if (command == "EXIT" || command == "exit" ||
                command == "QUIT" || command == "quit")
            {
                break;
            }

            try
            {
                const std::string result = processor.execute(command);
                if (!result.empty())
                {
                    std::cout << result;
                    if (result == "OK")
                    {
                        std::cout << '\n';
                    }
                }
            }
            catch (const std::exception &error)
            {
                std::cout << "ERROR: " << error.what() << '\n';
            }
        }

        bpm.flush_all();
    }
    catch (const std::exception &error)
    {
        std::cerr << "Database error: " << error.what() << '\n';
        return 1;
    }

    return 0;
}
