#pragma once

#include <cstdint>
#include <string_view>

namespace txt2img
{

    // Default port for the txt2img server
    inline constexpr std::uint16_t default_port = 7777;

    // Sets the username for the txt2img client
    void set_username(std::string_view username);

    // Starts listening for incoming connections on the specified port
    void listen(std::uint16_t port);

    // Sends a message to the txt2img server at the specified address and port
    void send_message(const char *address, std::uint16_t port, std::string_view message);

}