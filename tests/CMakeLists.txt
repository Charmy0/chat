function(chat_add_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE server_core Qt5::Test)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

chat_add_test(crypto_test)
chat_add_test(protocol_test)
chat_add_test(database_test)