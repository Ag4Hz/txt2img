cmake_minimum_required(VERSION 3.20)
project(txt2img
VERSION 0.1.0
LANGUAGES CXX)

find_package(boost_asio CONFIG REQUIRED)
find_package(Threads REQUIRED)

add_executable(txt2img main.cpp src/core.cpp src/listener.cpp)
target_include_directories(txt2img PRIVATE include)
target_compile_features(txt2img PRIVATE cxx_std_20)
target_link_libraries(txt2img PRIVATE Boost::asio Threads::Threads)
