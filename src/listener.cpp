#include <txt2img/core/core.hpp>
#include "user_path.hpp"

#include <utility>
#include <boost/asio.hpp>

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <memory>
#include <random>
#include <string>
#include <system_error>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#include <vector>
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace asio = boost::asio;
namespace fs = std::filesystem;
using asio::ip::tcp;
using namespace std::chrono_literals;

namespace txt2img
{
    namespace
    {
        class ListenerLock
        {
        public:
            explicit ListenerLock(const fs::path &path)
            {
#ifdef _WIN32
                handle = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0,
                                     nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
                if (handle == INVALID_HANDLE_VALUE)
                {
                    const auto error = GetLastError();
                    if (error != ERROR_SHARING_VIOLATION)
                    {
                        throw std::system_error(error, std::system_category(), "Open listener lock");
                    }
                }
#else
                fd = open(path.c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600);
                if (fd < 0)
                {
                    throw std::system_error(errno, std::generic_category(), "Open listener lock");
                }
                if (flock(fd, LOCK_EX | LOCK_NB) < 0)
                {
                    const int error = errno;
                    close(fd);
                    fd = -1;
                    if (error != EWOULDBLOCK)
                    {
                        throw std::system_error(error, std::generic_category(), "Lock listener");
                    }
                }
#endif
            }

            ~ListenerLock()
            {
#ifdef _WIN32
                if (acquired())
                {
                    CloseHandle(handle);
                }
#else
                if (acquired())
                {
                    close(fd);
                }
#endif
            }

            ListenerLock(const ListenerLock &) = delete;
            ListenerLock &operator=(const ListenerLock &) = delete;

            bool acquired() const
            {
#ifdef _WIN32
                return handle != INVALID_HANDLE_VALUE;
#else
                return fd >= 0;
#endif
            }

        private:
#ifdef _WIN32
            HANDLE handle = INVALID_HANDLE_VALUE;
#else
            int fd = -1;
#endif
        };

        bool valid_token(std::string_view token)
        {
            return !token.empty() && token.size() <= 64 &&
                   token.find_first_not_of("0123456789-") == std::string_view::npos;
        }

        std::string current_token(const fs::path &directory)
        {
            std::ifstream file(directory / "active");
            std::string token;
            std::getline(file, token);
            return valid_token(token) ? token : std::string{};
        }

        struct ListenerState
        {
            fs::path active_file;
            fs::path ready_marker;

            ~ListenerState()
            {
                std::error_code ignored;
                fs::remove(ready_marker, ignored);
                fs::remove(active_file, ignored);
            }

            void publish(std::string_view token) const
            {
                // Publish atomically so a stop request cannot read a partial token.
                const auto pending = active_file.parent_path() / "starting";
                std::ofstream file(pending);
                file << token << '\n';
                file.close();
                if (!file)
                {
                    throw std::runtime_error("Could not save listener state");
                }
                fs::create_directory(ready_marker);
                fs::rename(pending, active_file);
            }
        };

#ifdef _WIN32
        bool write_above_prompt(HANDLE output, std::string_view message)
        {
            CONSOLE_SCREEN_BUFFER_INFO screen{};
            if (!GetConsoleScreenBufferInfo(output, &screen))
            {
                return false;
            }

            const auto code_page = GetConsoleOutputCP();
            const auto size = static_cast<int>(message.size());
            const int length = MultiByteToWideChar(code_page, 0, message.data(), size, nullptr, 0);
            if (length == 0)
            {
                return false;
            }
            std::wstring text(length, L'\0');
            if (!MultiByteToWideChar(code_page, 0, message.data(), size, text.data(), length))
            {
                return false;
            }

            const auto &window = screen.srWindow;
            const short width = window.Right - window.Left + 1;
            const short cursor_row = screen.dwCursorPosition.Y;
            if (width <= 0 || cursor_row < window.Top || cursor_row > window.Bottom)
            {
                return false;
            }

            // Write directly to console cells so the shell keeps its cursor and edit buffer.
            CHAR_INFO blank{};
            blank.Char.UnicodeChar = L' ';
            blank.Attributes = screen.wAttributes;
            const auto columns = static_cast<std::size_t>(width);
            const auto available_rows = static_cast<std::size_t>(window.Bottom - window.Top);
            std::vector<CHAR_INFO> cells;
            std::size_t column = 0;
            bool next_row = true;
            for (const wchar_t character : text)
            {
                if (character == L'\r')
                {
                    continue;
                }
                if (next_row || (column == columns && character != L'\n'))
                {
                    if (cells.size() / columns == available_rows)
                    {
                        return false;
                    }
                    cells.resize(cells.size() + columns, blank);
                    column = 0;
                    next_row = false;
                }
                if (character == L'\n')
                {
                    next_row = true;
                    continue;
                }
                cells[cells.size() - columns + column].Char.UnicodeChar =
                    character < L' ' ? L' ' : character;
                ++column;
            }
            if (cells.empty())
            {
                return true;
            }

            const auto rows = static_cast<short>(cells.size() / columns);
            short first_row;
            if (rows <= cursor_row - window.Top)
            {
                const SMALL_RECT history{window.Left, window.Top, window.Right,
                                         static_cast<short>(cursor_row - 1)};
                const COORD destination{window.Left, static_cast<short>(window.Top - rows)};
                if (!ScrollConsoleScreenBufferW(output, &history, &history, destination, &blank))
                {
                    return false;
                }
                first_row = static_cast<short>(cursor_row - rows);
            }
            else if (rows <= window.Bottom - cursor_row)
            {
                first_row = static_cast<short>(cursor_row + 1);
            }
            else
            {
                return false;
            }

            SMALL_RECT target{window.Left, first_row, window.Right,
                              static_cast<short>(first_row + rows - 1)};
            return WriteConsoleOutputW(output, cells.data(), {width, rows}, {0, 0}, &target);
        }
#endif

        struct ShellPrompt
        {
#ifndef _WIN32
            ShellPrompt()
            {
#if defined(SYS_pidfd_open) && defined(SYS_pidfd_send_signal)
                const char *terminal = std::getenv("TERM");
                if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO) ||
                    !terminal || std::string_view(terminal) == "dumb")
                {
                    return;
                }

                const auto parent = getppid();
                std::ifstream process("/proc/" + std::to_string(parent) + "/comm");
                std::string name;
                if (std::getline(process, name) && name == "bash")
                {
                    group = getpgid(parent);
                    descriptor = static_cast<int>(syscall(SYS_pidfd_open, parent, 0U));
                }
#endif
            }

            ~ShellPrompt()
            {
                if (available())
                {
                    close(descriptor);
                }
            }

            ShellPrompt(const ShellPrompt &) = delete;
            ShellPrompt &operator=(const ShellPrompt &) = delete;

            bool available() const { return descriptor >= 0; }

            bool is_editing() const
            {
                termios settings{};
                return available() && group > 0 && tcgetpgrp(STDOUT_FILENO) == group &&
                       tcgetattr(STDIN_FILENO, &settings) == 0 && !(settings.c_lflag & ICANON);
            }

            void redraw() const
            {
#if defined(SYS_pidfd_open) && defined(SYS_pidfd_send_signal)
                // Readline redraws its input when Bash handles SIGWINCH.
                syscall(SYS_pidfd_send_signal, descriptor, SIGWINCH, nullptr, 0U);
#endif
            }

        private:
            pid_t group = -1;
            int descriptor = -1;
#endif
        };

        asio::awaitable<void> receive_messages(tcp::acceptor &listener,
                                              [[maybe_unused]] const ShellPrompt &prompt)
        {
#ifdef _WIN32
            const auto output = GetStdHandle(STD_OUTPUT_HANDLE);
            DWORD console_mode;
            const bool shared_terminal = GetConsoleMode(output, &console_mode);
#else
            const bool shared_terminal = prompt.available();
#endif
            for (;;)
            {
                auto peer = co_await listener.async_accept(asio::use_awaitable);
                boost::system::error_code endpoint_error;
                const auto remote = peer.remote_endpoint(endpoint_error);
                const std::string sender_address = endpoint_error ? "unknown" : remote.address().to_string();
                const std::string prefix = "[" + sender_address + "] ";

                boost::system::error_code error;
                char buffer[4096];
                bool received_message = false;

                std::string message;
                bool buffer_for_terminal = shared_terminal;
                constexpr std::size_t render_limit = 64 * 1024;
                do
                {
                    const auto count = co_await peer.async_read_some(
                        asio::buffer(buffer), asio::redirect_error(asio::use_awaitable, error));
                    if (count == 0)
                    {
                        continue;
                    }
                    if (!received_message)
                    {
                        received_message = true;
                        if (buffer_for_terminal)
                        {
                            message = prefix;
                        }
                        else
                        {
                            std::cout << prefix;
                        }
                    }
                    if (buffer_for_terminal)
                    {
                        if (count <= render_limit - message.size())
                        {
                            message.append(buffer, count);
                            continue;
                        }
                        std::cout << message;
                        buffer_for_terminal = false;
                    }
                    std::cout.write(buffer, static_cast<std::streamsize>(count));
                } while (!error);

                if (received_message)
                {
                    if (buffer_for_terminal)
                    {
#ifdef _WIN32
                        if (!write_above_prompt(output, message))
                        {
                            std::cout << message << std::endl;
                        }
#else
                        const bool redraw_prompt = prompt.is_editing();
                        if (redraw_prompt)
                        {
                            std::cout << "\r\x1b[2K";
                        }
                        std::cout << message << std::endl;
                        if (redraw_prompt)
                        {
                            prompt.redraw();
                        }
#endif
                    }
                    else
                    {
                        std::cout << std::endl;
                    }
                }
                if (error != asio::error::eof)
                {
                    std::cerr << "Receive failed: " << error.message() << '\n';
                }
            }
        }

        asio::awaitable<void> wait_for_stop(asio::io_context &io, const fs::path &marker)
        {
            asio::steady_timer timer(io);
            while (fs::exists(marker) && std::cout)
            {
                timer.expires_after(100ms);
                co_await timer.async_wait(asio::use_awaitable);
            }
            io.stop();
        }

        void run_listener(std::uint16_t port, const fs::path &directory, std::string_view token,
                          const ShellPrompt &prompt)
        {
            if (!valid_token(token))
            {
                throw std::invalid_argument("Invalid listener token");
            }

            const ListenerLock lock(directory / "lock");
            if (!lock.acquired())
            {
                throw std::runtime_error("A listener is already running. Stop it with txt2img -k");
            }

            const ListenerState state{directory / "active", directory / token};
            fs::remove(state.active_file);

            asio::io_context io;
            const tcp::endpoint endpoint(tcp::v4(), port);
#ifdef _WIN32
            tcp::acceptor listener(io, endpoint, false);
#else
            tcp::acceptor listener(io, endpoint);
#endif
            const auto report_error = [](std::exception_ptr error)
            {
                if (error)
                {
                    std::rethrow_exception(error);
                }
            };
            asio::co_spawn(io, receive_messages(listener, prompt), report_error);
            asio::co_spawn(io, wait_for_stop(io, state.ready_marker), report_error);
            state.publish(token);
            io.run();
        }
    }

#ifdef _WIN32
    void run_listener_worker(std::uint16_t port, std::string_view token)
    {
        run_listener(port, user_directory() / ".txt2img-listener", token, ShellPrompt{});
    }
#endif

    void start_listener(std::uint16_t port)
    {
        const auto directory = user_directory() / ".txt2img-listener";
        fs::create_directory(directory);
        std::random_device random;
        const auto token = std::to_string(random()) + "-" + std::to_string(random());

#ifdef _WIN32
        std::wstring executable(32768, L'\0');
        const auto length = GetModuleFileNameW(nullptr, executable.data(),
                                               static_cast<DWORD>(executable.size()));
        if (length == 0 || length == executable.size())
        {
            throw std::system_error(GetLastError(), std::system_category(), "Find txt2img executable");
        }
        executable.resize(length);
        auto command = L"\"" + executable + L"\" --listener-worker " + std::to_wstring(port) +
                       L" " + std::wstring(token.begin(), token.end());
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        startup.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
        startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
        PROCESS_INFORMATION child{};
        if (!CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, TRUE,
                            CREATE_NEW_PROCESS_GROUP, nullptr, nullptr, &startup, &child))
        {
            throw std::system_error(GetLastError(), std::system_category(), "Start listener");
        }
        CloseHandle(child.hThread);
        const std::unique_ptr<void, decltype(&CloseHandle)> process(child.hProcess, CloseHandle);
#else
        const ShellPrompt prompt;
        const auto child = fork();
        if (child < 0)
        {
            throw std::system_error(errno, std::generic_category(), "Start listener");
        }
        if (child == 0)
        {
            if (setpgid(0, 0) < 0)
            {
                throw std::system_error(errno, std::generic_category(), "Set listener process group");
            }
            std::signal(SIGTTOU, SIG_IGN);
            run_listener(port, directory, token, prompt);
            return;
        }
#endif

        const auto deadline = std::chrono::steady_clock::now() + 5s;
        while (std::chrono::steady_clock::now() < deadline)
        {
#ifdef _WIN32
            const auto status = WaitForSingleObject(process.get(), 0);
            if (status == WAIT_FAILED)
            {
                throw std::system_error(GetLastError(), std::system_category(), "Wait for listener");
            }
            const bool stopped = status == WAIT_OBJECT_0;
#else
            const auto status = waitpid(child, nullptr, WNOHANG);
            if (status < 0 && errno != EINTR)
            {
                throw std::system_error(errno, std::generic_category(), "Wait for listener");
            }
            const bool stopped = status == child;
#endif
            if (stopped)
            {
                throw std::runtime_error("Listener failed to start");
            }
            if (current_token(directory) == token && fs::exists(directory / token))
            {
                std::cout << "Listening on port " << port << std::endl;
                return;
            }
            std::this_thread::sleep_for(20ms);
        }

#ifdef _WIN32
        TerminateProcess(process.get(), 1);
#else
        kill(child, SIGTERM);
        waitpid(child, nullptr, 0);
#endif
        throw std::runtime_error("Timed out starting the listener");
    }

    void stop_listener()
    {
        const auto directory = user_directory() / ".txt2img-listener";
        if (!fs::exists(directory) || ListenerLock(directory / "lock").acquired())
        {
            std::cout << "No listener is running\n";
            return;
        }

        const auto token = current_token(directory);
        if (token.empty())
        {
            throw std::runtime_error("Listener state is changing. Try again");
        }
        fs::remove(directory / token);

        const auto deadline = std::chrono::steady_clock::now() + 5s;
        while (std::chrono::steady_clock::now() < deadline)
        {
            if (ListenerLock(directory / "lock").acquired() || current_token(directory) != token)
            {
                std::cout << "Listener stopped\n";
                return;
            }
            std::this_thread::sleep_for(20ms);
        }
        throw std::runtime_error("Timed out stopping the listener");
    }
}
