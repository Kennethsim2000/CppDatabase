#include "tcp_server.h"

#include <arpa/inet.h>
#include <cerrno>
#include <cctype>
#include <csignal>
#include <iostream>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <unistd.h>

#include <netinet/in.h>

using namespace db;

namespace
{
    void send_all(int socket_fd, const std::string &message)
    {
        std::size_t sent = 0;
        while (sent < message.size())
        {
            const ssize_t count = send(
                socket_fd,
                message.data() + sent,
                message.size() - sent,
                0);

            if (count < 0 && errno == EINTR)
            {
                continue;
            }
            if (count <= 0)
            {
                throw std::runtime_error("Failed to send response to client");
            }

            sent += static_cast<std::size_t>(count);
        }
    }

    std::string uppercase(std::string value)
    {
        for (char &ch : value)
        {
            ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        }
        return value;
    }

    void send_response(int socket_fd, const std::string &result)
    {
        std::string response = result;
        if (!response.empty() && response.back() != '\n')
        {
            response.push_back('\n');
        }
        response += "END\n";
        send_all(socket_fd, response);
    }
}

TCPServer::TCPServer(CommandProcessor &processor)
    : processor_(processor)
{
}

void TCPServer::run(std::uint16_t port)
{
    // Avoid terminating the server if a client disconnects while we send a response.
    std::signal(SIGPIPE, SIG_IGN);

    const int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0)
    {
        throw std::runtime_error("Failed to create TCP socket");
    }

    int reuse_address = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &reuse_address, sizeof(reuse_address));

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(port);

    if (bind(server_fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) < 0)
    {
        close(server_fd);
        throw std::runtime_error("Failed to bind TCP server port");
    }

    if (listen(server_fd, 5) < 0)
    {
        close(server_fd);
        throw std::runtime_error("Failed to listen on TCP socket");
    }

    std::cout << "CppDatabase server listening on port " << port << '\n';

    bool shutdown_requested = false;
    while (!shutdown_requested)
    {
        const int client_fd = accept(server_fd, nullptr, nullptr);
        if (client_fd < 0)
        {
            if (errno == EINTR)
            {
                continue;
            }
            close(server_fd);
            throw std::runtime_error("Failed to accept TCP client");
        }

        try
        {
            shutdown_requested = handle_client(client_fd);
        }
        catch (const std::exception &error)
        {
            std::cerr << "Client connection error: " << error.what() << '\n';
        }
        close(client_fd);
    }

    close(server_fd);
}

bool TCPServer::handle_client(int client_fd)
{
    char buffer[4096];
    std::string pending;

    while (true)
    {
        const ssize_t received = recv(client_fd, buffer, sizeof(buffer), 0);
        if (received < 0 && errno == EINTR)
        {
            continue;
        }
        if (received < 0)
        {
            throw std::runtime_error("Failed to receive command from client");
        }
        if (received == 0)
        {
            return false;
        }

        pending.append(buffer, static_cast<std::size_t>(received));

        std::size_t newline = pending.find('\n');
        while (newline != std::string::npos)
        {
            const std::string command = pending.substr(0, newline);
            pending.erase(0, newline + 1);

            std::string normalized = uppercase(command);
            if (!normalized.empty() && normalized.back() == '\r')
            {
                normalized.pop_back();
            }

            if (normalized == "SHUTDOWN")
            {
                send_response(client_fd, "SERVER SHUTTING DOWN");
                return true;
            }
            if (normalized == "EXIT" || normalized == "QUIT")
            {
                send_response(client_fd, "BYE");
                return false;
            }

            try
            {
                send_response(client_fd, processor_.execute(command));
            }
            catch (const std::exception &error)
            {
                send_response(client_fd, std::string("ERROR: ") + error.what());
            }

            newline = pending.find('\n');
        }
    }
}
