#include <txt2img/core/core.hpp>

#include <utility>
#include <boost/asio.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace asio = boost::asio;
using asio::ip::tcp;

namespace txt2img
{
    namespace
    {

        std::filesystem::path username_path()
        {
#ifdef _WIN32
            const char *home = std::getenv("USERPROFILE");
#else
            const char *home = std::getenv("HOME");
#endif

            if (home == nullptr || *home == '\0')
            {
                throw std::runtime_error("Could not find your home directory");
            }

            return std::filesystem::path(home) / ".txt2img-username";
        }

        std::string load_username()
        {
            std::ifstream file(username_path());
            std::string username;

            if (!std::getline(file, username) || username.empty())
            {
                throw std::runtime_error("Set your username first with txt2img -u \"Your Name\"");
            }

            return username;
        }

    }

    void set_username(std::string_view username)
    {
        if (username.empty() || username.find_first_of("\r\n") != std::string_view::npos)
        {
            throw std::invalid_argument("Username must be a non-empty single line");
        }

        std::ofstream file(username_path());
        file << username << '\n';
        file.close();

        if (!file)
        {
            throw std::runtime_error("Could not save your username");
        }
    }

    void listen(std::uint16_t port)
    {
        asio::io_context io;
        tcp::acceptor listener(io, tcp::endpoint(tcp::v4(), port));

        std::cout << "Listening on port " << port << std::endl;

        for (;;)
        {
            auto peer = listener.accept();
            boost::system::error_code error;
            char buffer[4096];

            do
            {
                const auto count = peer.read_some(asio::buffer(buffer), error);
                std::cout.write(buffer, static_cast<std::streamsize>(count));
            } while (!error);

            std::cout << std::endl;

            if (error != asio::error::eof)
            {
                std::cerr << "Receive failed: " << error.message() << '\n';
            }
        }
    }

    void send_message(const char *address, std::uint16_t port, std::string_view message)
    {
        std::string text = load_username();
        text += ": ";
        text += message;

        asio::io_context io;
        tcp::resolver resolver(io);
        tcp::socket peer(io);

        asio::connect(peer, resolver.resolve(tcp::v4(), address, std::to_string(port)));
        asio::write(peer, asio::buffer(text));
        peer.shutdown(tcp::socket::shutdown_send);
    }

}