#pragma once

#include <cstdint>

#include "command_processor.h"

namespace db
{
    // Accepts TCP clients and forwards their line-based commands to CommandProcessor.
    class TCPServer
    {
    public:
        explicit TCPServer(CommandProcessor &processor);

        // Listens on all network interfaces. SHUTDOWN stops the server cleanly.
        void run(std::uint16_t port);

        // Handles an already-connected client. Returns true when SHUTDOWN is received.
        bool handle_client(int client_fd);

    private:
        CommandProcessor &processor_;
    };
}
