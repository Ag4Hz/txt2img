# txt2img

txt2img is an early command-line chat application for Windows and Linux. It currently sends plaintext messages directly between peers over IPv4 TCP. Hiding messages inside images is a future goal.

## Build

Build from the directory containing `CMakeLists.txt`. Both platforms use CMake, Git, and vcpkg. During the first configure, the vcpkg toolchain installs the dependencies listed in `vcpkg.json`. [vcpkg manifest mode](https://learn.microsoft.com/en-us/vcpkg/consume/manifest-mode)

### Windows (x64)

Install Visual Studio 2022 or its Build Tools with the **Desktop development with C++** workload. In PowerShell, make sure CMake 3.21 or newer and Git are available. The [Visual Studio generator](https://cmake.org/cmake/help/latest/generator/Visual%20Studio%2017%202022.html) selects MSVC for the `x64-windows` vcpkg triplet.

If you do not already have vcpkg, run these commands once:

```powershell
$env:VCPKG_ROOT = "$env:USERPROFILE\vcpkg"
git clone https://github.com/microsoft/vcpkg.git "$env:VCPKG_ROOT"
& "$env:VCPKG_ROOT\bootstrap-vcpkg.bat"
```

If you already have vcpkg, set `VCPKG_ROOT` to that checkout instead. From the txt2img repository root, run:

```powershell
cmake -S . -B build-msvc -G "Visual Studio 17 2022" -A x64 `
  "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows
cmake --build build-msvc --config Release
```

The executable is `build-msvc\Release\txt2img.exe`. If you previously configured with another compiler or added the vcpkg toolchain after the first configure, choose a fresh build directory so CMake loads the toolchain during its first configure.

### Linux (x86-64)

Install a C++20 compiler and the build tools. On Debian or Ubuntu, run:

```bash
sudo apt update
sudo apt install build-essential cmake ninja-build git curl zip unzip tar \
  pkg-config autoconf automake libtool
```

Check that `cmake --version` reports 3.20 or newer. If you do not already have vcpkg, run these commands once:

```bash
export VCPKG_ROOT="$HOME/vcpkg"
git clone https://github.com/microsoft/vcpkg.git "$VCPKG_ROOT"
"$VCPKG_ROOT/bootstrap-vcpkg.sh"
```

If you already have vcpkg, set `VCPKG_ROOT` to that checkout instead. From the txt2img repository root, run:

```bash
cmake -S . -B build -G Ninja \
  "-DCMAKE_TOOLCHAIN_FILE=$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
  -DVCPKG_TARGET_TRIPLET=x64-linux -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

The executable is `build/txt2img`.

## Send a message

Open two terminals in the repository root. Start the listener in the first terminal, then set a sender name and send a message from the second.

### Windows PowerShell

```powershell
# Terminal 1
.\build-msvc\Release\txt2img.exe --listen

# Terminal 2
.\build-msvc\Release\txt2img.exe -u "Bob"
.\build-msvc\Release\txt2img.exe 127.0.0.1 -m "Hello, Alice"
```

### Linux

```bash
# Terminal 1
./build/txt2img --listen

# Terminal 2
./build/txt2img -u "Bob"
./build/txt2img 127.0.0.1 -m "Hello, Alice"
```

The listener prints `Bob: Hello, Alice`. The `-u` option (also `--username`) saves the display name for later sends. The `--listen` option (also `-l`) receives messages until you press `Ctrl+C`.

The default port is `7777`. For a custom port, use `--listen 9000` on the receiver and `127.0.0.1 9000 -m "Hello"` on the sender. To send between two computers on a LAN, use the receiver's LAN IPv4 address and allow inbound TCP on the chosen port in its firewall.
