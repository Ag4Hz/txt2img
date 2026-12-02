#include <txt2img/core/core.hpp>
#include "user_path.hpp"

#include <utility>
#include <boost/asio.hpp>

#include <fstream>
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
            return user_directory() / ".txt2img-username";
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
