cmake_minimum_required(VERSION 3.10)
project(raknet-proxy VERSION 0.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include_directories(include)
add_executable(raknet-proxy src/main.cpp src/server.cpp src/client.cpp)
