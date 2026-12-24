# Included by every project this repository builds, its dependencies too (CMAKE_PROJECT_INCLUDE): file names a
# compiler writes into its output, and lld's name for the debug file, lose the folders of the build machine.
foreach(_folder IN LISTS FUMAROLE_PLAIN_PATHS)
    add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX>:-ffile-prefix-map=${_folder}>")
endforeach()
if(MINGW)
    add_link_options("-Wl,-Xlink=-pdbaltpath:%_PDB%")
endif()
