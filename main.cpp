#include <txt2img/core/core.hpp>

#include <charconv>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace
{

    std::uint16_t parse_port(std::string_view text)
    {
        unsigned int port = 0;
        const auto end = text.data() + text.size();
        const auto [next, error] = std::from_chars(text.data(), end, port);

        if (error != std::errc{} || next != end || port == 0 || port > 65535)
        {
            throw std::invalid_argument("Port must be a number from 1 to 65535");
        }

        return static_cast<std::uint16_t>(port);
    }

}

int main(int argc, char *argv[])
{
    try
    {
        const std::string_view command = argc > 1 ? argv[1] : "";

        // Set username if --username / -u argument is provided
        if ((command == "-u" || command == "--username") && argc == 3)
        {
            txt2img::set_username(argv[2]);
            return 0;
        }

        // Start listening if --listen / -l argument is provided
        if ((command == "--listen" || command == "-l") && (argc == 2 || argc == 3))
        {
            const auto port = argc == 3 ? parse_port(argv[2]) : txt2img::default_port;
            txt2img::listen(port);
            return 0;
        }

        // If the command is not -u / --username or --listen / -l, and the arguments match the pattern for sending a message, send the message to the specified address and port
        if (command != "-u" && command != "--username" && command != "--listen" && command != "-l" &&
            (argc == 4 || argc == 5) && std::string_view(argv[argc - 2]) == "-m")
        {
            const auto port = argc == 5 ? parse_port(argv[2]) : txt2img::default_port;
            txt2img::send_message(argv[1], port, argv[argc - 1]);
            return 0;
        }

        std::cerr << "Usage:\n"
                  << "  txt2img -u <username>\n"
                  << "  txt2img --username <username>\n"
                  << "  txt2img -l [port]\n"
                  << "  txt2img --listen [port]\n"
                  << "  txt2img <address> [port] -m \"message\"\n";
    }
    catch (const std::exception &error)
    {
        std::cerr << "txt2img: " << error.what() << '\n';
    }

    return 1;
}