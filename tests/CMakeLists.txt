add_executable(logon_refusal_test logon_refusal_test.cpp)
target_link_libraries(logon_refusal_test PRIVATE fumarole_session)
target_compile_options(logon_refusal_test PRIVATE -Wall -Wextra)
add_executable(workshop_item_store_test workshop_item_store_test.cpp)
target_link_libraries(workshop_item_store_test PRIVATE fumarole_content fumarole_session)
target_compile_options(workshop_item_store_test PRIVATE -Wall -Wextra)
add_test(NAME workshop_item_store
    COMMAND workshop_item_store_test "${CMAKE_CURRENT_BINARY_DIR}/workshop-item-store")
add_test(NAME logon_refusal COMMAND logon_refusal_test "${CMAKE_CURRENT_BINARY_DIR}/logon-refusal")

add_executable(installer_status_test installer_status_test.cpp)
target_include_directories(installer_status_test PRIVATE "${PROJECT_SOURCE_DIR}/src")
target_compile_options(installer_status_test PRIVATE -Wall -Wextra)
add_test(NAME installer_status COMMAND installer_status_test)

add_executable(stats_files_test stats_files_test.cpp)
target_link_libraries(stats_files_test PRIVATE fumarole_session)
target_compile_options(stats_files_test PRIVATE -Wall -Wextra)
add_test(NAME stats_files COMMAND stats_files_test "${CMAKE_CURRENT_BINARY_DIR}/stats-files")

add_executable(game_join_test game_join_test.cpp)
target_link_libraries(game_join_test PRIVATE fumarole_session)
target_compile_options(game_join_test PRIVATE -Wall -Wextra)
add_test(NAME game_join COMMAND game_join_test)

add_executable(message_parts_test message_parts_test.cpp)
target_link_libraries(message_parts_test PRIVATE fumarole_session)
target_compile_options(message_parts_test PRIVATE -Wall -Wextra)
add_test(NAME message_parts COMMAND message_parts_test)

add_executable(steam_library_test steam_library_test.cpp)
target_link_libraries(steam_library_test PRIVATE fumarole_core)
target_compile_options(steam_library_test PRIVATE -Wall -Wextra)
add_test(NAME steam_library COMMAND steam_library_test "${CMAKE_CURRENT_BINARY_DIR}/steam-library")

add_executable(launch_option_test launch_option_test.cpp)
target_link_libraries(launch_option_test PRIVATE fumarole_core)
target_compile_options(launch_option_test PRIVATE -Wall -Wextra)
add_test(NAME launch_option COMMAND launch_option_test "${CMAKE_CURRENT_BINARY_DIR}/launch-option")

add_executable(wine_command_test wine_command_test.cpp)
target_link_libraries(wine_command_test PRIVATE fumarole_core)
target_compile_options(wine_command_test PRIVATE -Wall -Wextra)
add_test(NAME wine_command COMMAND wine_command_test "${CMAKE_CURRENT_BINARY_DIR}/wine-command")

add_executable(steamstub_shell_test steamstub_shell_test.cpp)
target_link_libraries(steamstub_shell_test PRIVATE fumarole_core)
target_compile_options(steamstub_shell_test PRIVATE -Wall -Wextra)
add_test(NAME steamstub_shell COMMAND steamstub_shell_test "${CMAKE_CURRENT_BINARY_DIR}/steamstub-shell")

add_executable(nearby_source_test nearby_source_test.cpp)
target_link_libraries(nearby_source_test PRIVATE fumarole_content fumarole_session)
target_compile_options(nearby_source_test PRIVATE -Wall -Wextra)
add_test(NAME nearby_source COMMAND nearby_source_test)

add_executable(app_info_store_test app_info_store_test.cpp)
target_link_libraries(app_info_store_test PRIVATE fumarole_session ZLIB::ZLIB)
target_compile_options(app_info_store_test PRIVATE -Wall -Wextra)
add_test(NAME app_info_store COMMAND app_info_store_test "${CMAKE_CURRENT_BINARY_DIR}/app-info-store")

add_executable(library_answer_test library_answer_test.cpp)
target_link_libraries(library_answer_test PRIVATE fumarole_session)
target_compile_options(library_answer_test PRIVATE -Wall -Wextra)
add_test(NAME library_answer COMMAND library_answer_test)

add_executable(steam_only_test steam_only_test.cpp)
target_link_libraries(steam_only_test PRIVATE fumarole_core)
target_compile_options(steam_only_test PRIVATE -Wall -Wextra)
add_test(NAME steam_only COMMAND steam_only_test "${CMAKE_CURRENT_BINARY_DIR}/steam-only")

add_executable(popcap_wrapper_test popcap_wrapper_test.cpp)
target_link_libraries(popcap_wrapper_test PRIVATE fumarole_core)
target_compile_options(popcap_wrapper_test PRIVATE -Wall -Wextra)
add_test(NAME popcap_wrapper COMMAND popcap_wrapper_test "${CMAKE_CURRENT_BINARY_DIR}/popcap-wrapper")

add_executable(made_programs_test made_programs_test.cpp)
target_link_libraries(made_programs_test PRIVATE fumarole_core lucent::lucent ZLIB::ZLIB)
target_compile_options(made_programs_test PRIVATE -Wall -Wextra)
add_test(NAME made_programs COMMAND made_programs_test "${CMAKE_CURRENT_BINARY_DIR}/made-programs")

add_executable(child_start_test child_start_test.cpp)
target_link_libraries(child_start_test PRIVATE fumarole_core fumarole_session)
target_compile_options(child_start_test PRIVATE -Wall -Wextra)
add_test(NAME child_start COMMAND child_start_test)

add_executable(prefix_user_test prefix_user_test.cpp)
target_link_libraries(prefix_user_test PRIVATE fumarole_core)
target_compile_options(prefix_user_test PRIVATE -Wall -Wextra)
add_test(NAME prefix_user COMMAND prefix_user_test "${CMAKE_CURRENT_BINARY_DIR}/prefix-user")

add_executable(prefix_update_test prefix_update_test.cpp)
target_link_libraries(prefix_update_test PRIVATE fumarole_core)
target_compile_options(prefix_update_test PRIVATE -Wall -Wextra)
add_test(NAME prefix_update COMMAND prefix_update_test "${CMAKE_CURRENT_BINARY_DIR}/prefix-update")

add_executable(session_gate_test session_gate_test.cpp)
target_link_libraries(session_gate_test PRIVATE fumarole_core)
target_compile_options(session_gate_test PRIVATE -Wall -Wextra)
add_test(NAME session_gate COMMAND session_gate_test "${CMAKE_CURRENT_BINARY_DIR}/session-gate")
