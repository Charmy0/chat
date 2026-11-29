add_library(client_core STATIC
    src/connection.cpp   src/connection.hpp
    src/chat_client.cpp  src/chat_client.hpp
)
target_link_libraries(client_core PUBLIC common Qt5::Core Qt5::Network)
target_include_directories(client_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

add_executable(client
    src/main.cpp
    src/login_window.cpp  src/login_window.hpp
    src/main_window.cpp   src/main_window.hpp
)
target_link_libraries(client PRIVATE client_core Qt5::Widgets)
