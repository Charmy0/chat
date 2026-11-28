find_package(PkgConfig REQUIRED)
pkg_check_modules(SODIUM REQUIRED IMPORTED_TARGET libsodium)

add_library(common STATIC
    protocol.cpp protocol.hpp
    crypto.cpp   crypto.hpp
)

target_link_libraries(common PUBLIC Qt5::Core Qt5::Network PkgConfig::SODIUM)
target_include_directories(common PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})