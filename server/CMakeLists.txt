add_executable(server
    src/main.cpp
    src/config.cpp        src/config.hpp
    src/database.cpp      src/database.hpp
    src/chat_service.cpp  src/chat_service.hpp
    src/session.cpp       src/session.hpp
    src/chat_server.cpp   src/chat_server.hpp
)

target_include_directories(server PRIVATE src)
target_link_libraries(server PRIVATE
    common
    Qt5::Core
    Qt5::Network
    Qt5::Sql
)