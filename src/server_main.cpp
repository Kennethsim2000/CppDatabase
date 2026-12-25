#include <iostream>
#include <stdexcept>
#include <string>

#include "buffer_pool.h"
#include "catalog.h"
#include "command_processor.h"
#include "disk_manager.h"
#include "tcp_server.h"

using namespace db;

int main(int argc, char **argv)
{
    const std::string database_file = argc > 1 ? argv[1] : "database.db";

    try
    {
        const int port_argument = argc > 2 ? std::stoi(argv[2]) : 9000;
        if (port_argument < 1 || port_argument > 65535)
        {
            std::cerr << "Port must be between 1 and 65535\n";
            return 1;
        }

        DiskManager disk(database_file);
        Catalog catalog(disk);
        BufferPoolManager bpm(disk, 10);
        CommandProcessor processor(disk, bpm, catalog);
        TCPServer server(processor);

        server.run(static_cast<std::uint16_t>(port_argument));
        bpm.flush_all();
    }
    catch (const std::exception &error)
    {
        std::cerr << "Database server error: " << error.what() << '\n';
        return 1;
    }

    return 0;
}
