add_executable(logon_refusal_test logon_refusal_test.cpp)
target_link_libraries(logon_refusal_test PRIVATE fumarole_session)
target_compile_options(logon_refusal_test PRIVATE -Wall -Wextra)
add_test(NAME logon_refusal COMMAND logon_refusal_test "${CMAKE_CURRENT_BINARY_DIR}/logon-refusal")
