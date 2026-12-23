# Steam message definitions from SteamDatabase/Protobufs (Unlicense), pinned by commit and hash.
set(FUMAROLE_PROTOBUFS_COMMIT "6c35e1ad6b5401e4f95cd0923e8145a23613516c")
set(FUMAROLE_PROTOBUFS_FILES
    "steammessages_base.proto|527a8e6408b7fe1f97069e98c5e5d47bffd321e92009a1a0d7a4b0b7f141089d"
    "enums.proto|b6dd52a7e97d548630a185001026f49cb6b40d2cb09830946ea2b9d4e99341b5"
    "encrypted_app_ticket.proto|f4669cdb81c01675917e0e39e16baf75ab1b8bd947667a40a61b2a41f4fdddd2"
    "steammessages_unified_base.steamclient.proto|b1e07001d591f1df08a8e1f486ef4e08cd3addb429b000756f032b58e0119a3a"
    "steammessages_auth.steamclient.proto|3bd184b5707aeef245ad9ce09e7b3d0cb68e2ae3496e7b70fd17730dd619c8de"
    "steammessages_clientserver.proto|fca809d35108dd06b60ec7bd09427505b0bb30d8c03d98b0fff3d7634b5165aa"
    "steammessages_clientserver_login.proto|beedb1526f280ddc59133f4ca8987c1043837003d38fa50f3079c4bee24ced1b"
    "steammessages_clientserver_appinfo.proto|493713f7e293fcab7deffdd3d9a0a4bbea964b1d34f9901c9f4facd0ff0d9121"
    "steammessages_clientserver_2.proto|29772a64601c8c3a1ce3427d4401e2483f0397f2e55ab0fdc861289a92833421"
    "steammessages_contentsystem.steamclient.proto|2315d394e32e72e001b42e91be412df1e8e4a649651551833095ed415232db72"
    "steammessages_clientserver_userstats.proto|eec49fa103457f141399a84d188413ffda340137d378bfef7dc5c485b32500c6"
    "steammessages_clientserver_lbs.proto|8522ddd24db3c912d741aa6bf1083b50451b2b0a55c7a90927077ac832b77055"
    "steammessages_clientserver_friends.proto|43cd4412d79a28c617092f5e6e881496193687c6358933b4f4b1fdfdef33d938"
    "steammessages_friendmessages.steamclient.proto|f113560f05cc2a848fd85edd3a7c1f282953538bf3772a084c9926aa66cc663e"
    "steammessages_client_objects.proto|b49d5ff36454fbb0c64932994b39538c0bcf3b5b1509381bade61c086e3467e9"
    "steammessages_cloud.steamclient.proto|393d61fb47fb40a9ac9b6912c0e663502d52da72b4d7f5bd0f021e5bf8a9275c"
    "enums_productinfo.proto|cd2067a2fc7842e589f264b13de27244f0d7396be7cb775ca711ed0c8903d9d6"
    "steammessages_publishedfile.steamclient.proto|88c52fe3425c4a7dfbbd56111281c69fef2a2f2b31a4c3f384db6864fd43e8ba"
    "content_manifest.proto|104b66386fd09b195bda60998aaa3568c668c52576143f50d8bae197c4955b04"
)

set(_proto_dir "${CMAKE_BINARY_DIR}/steam-protobufs/${FUMAROLE_PROTOBUFS_COMMIT}")
set(_gen_dir "${CMAKE_BINARY_DIR}/steam-protobufs-gen")
file(MAKE_DIRECTORY "${_gen_dir}")

if(TARGET protobuf::protoc)
    set(_protoc protobuf::protoc)
elseif(FUMAROLE_PROTOC)
    set(_protoc "${FUMAROLE_PROTOC}")
else()
    message(FATAL_ERROR "No protoc: set FUMAROLE_PROTOC to the host build's protoc")
endif()

set(_sources "")
foreach(_entry IN LISTS FUMAROLE_PROTOBUFS_FILES)
    string(REPLACE "|" ";" _parts "${_entry}")
    list(GET _parts 0 _file)
    list(GET _parts 1 _hash)
    set(_local "${_proto_dir}/${_file}")
    if(NOT EXISTS "${_local}")
        file(DOWNLOAD
            "https://raw.githubusercontent.com/SteamDatabase/Protobufs/${FUMAROLE_PROTOBUFS_COMMIT}/steam/${_file}"
            "${_local}"
            EXPECTED_HASH SHA256=${_hash}
            STATUS _status)
        list(GET _status 0 _code)
        if(NOT _code EQUAL 0)
            file(REMOVE "${_local}")
            message(FATAL_ERROR "Downloading ${_file} failed: ${_status}")
        endif()
    endif()
    string(REGEX REPLACE "\\.proto$" "" _stem "${_file}")
    set(_cc "${_gen_dir}/${_stem}.pb.cc")
    set(_h "${_gen_dir}/${_stem}.pb.h")
    add_custom_command(
        OUTPUT "${_cc}" "${_h}"
        COMMAND ${_protoc}
            "--proto_path=${_proto_dir}"
            "--cpp_out=${_gen_dir}"
            "${_local}"
        DEPENDS "${_local}" ${_protoc}
        COMMENT "protoc ${_file}"
        VERBATIM)
    list(APPEND _sources "${_cc}")
endforeach()

add_library(fumarole_steam_protobufs STATIC ${_sources})
target_include_directories(fumarole_steam_protobufs SYSTEM PUBLIC "${_gen_dir}")
target_link_libraries(fumarole_steam_protobufs PUBLIC protobuf::libprotobuf)
if(MSVC)
    target_compile_options(fumarole_steam_protobufs PRIVATE /w)
else()
    target_compile_options(fumarole_steam_protobufs PRIVATE -w)
endif()
