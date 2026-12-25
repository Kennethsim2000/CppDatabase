#include <gtest/gtest.h>

#include <cstdio>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

#include "buffer_pool.h"
#include "catalog.h"
#include "command_processor.h"
#include "disk_manager.h"
#include "tcp_server.h"

using namespace db;

namespace
{
    std::string read_response(int socket_fd)
    {
        std::string response;
        char buffer[256];

        while (response.find("END\n") == std::string::npos)
        {
            const ssize_t received = recv(socket_fd, buffer, sizeof(buffer), 0);
            if (received <= 0)
            {
                break;
            }
            response.append(buffer, static_cast<std::size_t>(received));
        }

        return response;
    }
}

TEST(TCPServerTest, ProcessesCommandsFromConnectedClient)
{
    constexpr const char *DB_FILE = "tcp_server_test.db";
    std::remove(DB_FILE);

    DiskManager disk(DB_FILE);
    Catalog catalog(disk);
    BufferPoolManager bpm(disk, 10);
    CommandProcessor processor(disk, bpm, catalog);
    TCPServer server(processor);

    int sockets[2];
    ASSERT_EQ(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets), 0);

    bool shutdown_requested = false;
    std::thread server_thread([&] {
        shutdown_requested = server.handle_client(sockets[1]);
        close(sockets[1]);
    });

    const std::string create_command =
        "CREATE TABLE users (id INTEGER, name VARCHAR)\n";
    ASSERT_EQ(send(sockets[0], create_command.data(), create_command.size(), 0),
              static_cast<ssize_t>(create_command.size()));
    EXPECT_EQ(read_response(sockets[0]), "OK\nEND\n");

    const std::string insert_command = "INSERT INTO users VALUES (1, 'Kenneth')\n";
    ASSERT_EQ(send(sockets[0], insert_command.data(), insert_command.size(), 0),
              static_cast<ssize_t>(insert_command.size()));
    EXPECT_EQ(read_response(sockets[0]), "OK\nEND\n");

    const std::string select_command = "SELECT * FROM users\n";
    ASSERT_EQ(send(sockets[0], select_command.data(), select_command.size(), 0),
              static_cast<ssize_t>(select_command.size()));
    EXPECT_EQ(read_response(sockets[0]), "1 | Kenneth\nEND\n");

    const std::string shutdown_command = "SHUTDOWN\n";
    ASSERT_EQ(send(sockets[0], shutdown_command.data(), shutdown_command.size(), 0),
              static_cast<ssize_t>(shutdown_command.size()));
    EXPECT_EQ(read_response(sockets[0]), "SERVER SHUTTING DOWN\nEND\n");

    close(sockets[0]);
    server_thread.join();
    EXPECT_TRUE(shutdown_requested);

    bpm.flush_all();
    std::remove(DB_FILE);
}
