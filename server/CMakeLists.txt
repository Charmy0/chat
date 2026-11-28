add_library(server_core STATIC
    src/config.cpp        src/config.hpp
    src/database.cpp      src/database.hpp
    src/chat_service.cpp  src/chat_service.hpp
    src/session.cpp       src/session.hpp
    src/chat_server.cpp   src/chat_server.hpp
)
target_link_libraries(server_core PUBLIC common Qt5::Core Qt5::Network Qt5::Sql)
target_include_directories(server_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

add_executable(server src/main.cpp)
target_link_libraries(server PRIVATE server_core)

set_target_properties(server PROPERTIES AUTOMOC OFF)
