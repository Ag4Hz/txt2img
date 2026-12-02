#pragma once

#include <cstdlib>
#include <filesystem>
#include <stdexcept>

namespace txt2img
{
    inline std::filesystem::path user_directory()
    {
#ifdef _WIN32
        const wchar_t *directory = _wgetenv(L"USERPROFILE");
#else
        const char *directory = std::getenv("HOME");
#endif
        if (directory == nullptr || *directory == 0)
        {
            throw std::runtime_error("Could not find your home directory");
        }

        return directory;
    }
}
