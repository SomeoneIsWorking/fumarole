add_executable(logon_refusal_test logon_refusal_test.cpp)
target_link_libraries(logon_refusal_test PRIVATE fumarole_session)
target_compile_options(logon_refusal_test PRIVATE -Wall -Wextra)
add_test(NAME logon_refusal COMMAND logon_refusal_test "${CMAKE_CURRENT_BINARY_DIR}/logon-refusal")

add_executable(installer_status_test installer_status_test.cpp)
target_include_directories(installer_status_test PRIVATE "${PROJECT_SOURCE_DIR}/src")
target_compile_options(installer_status_test PRIVATE -Wall -Wextra)
add_test(NAME installer_status COMMAND installer_status_test)
