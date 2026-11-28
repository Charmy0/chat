cmake_minimum_required(VERSION 3.16)
project(chat LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt5 5.15 REQUIRED COMPONENTS Core Network Sql Widgets Test)

enable_testing()

add_subdirectory(common)
add_subdirectory(server)
# add_subdirectory(client)
# add_subdirectory(tests)