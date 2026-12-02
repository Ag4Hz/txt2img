#pragma once

#include <cstdint>
#include <string_view>

namespace txt2img
{

    // Default port for the txt2img server
    inline constexpr std::uint16_t default_port = 7777;

    // Sets the username for the txt2img client
    void set_username(std::string_view username);

    // Starts a background listener that writes to the current terminal
    void start_listener(std::uint16_t port);
    void stop_listener();

#ifdef _WIN32
    // Entry point for the listener process started by start_listener
    void run_listener_worker(std::uint16_t port, std::string_view token);
#endif

    // Sends a message to the txt2img server at the specified address and port
    void send_message(const char *address, std::uint16_t port, std::string_view message);

}
