cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(FoloToy-AI-Passport)

# Package the game as a separate bootable application with its own BSP and RAM.
idf_build_get_property(pokewalk_python PYTHON)
set(pokewalk_tools "${CMAKE_CURRENT_SOURCE_DIR}/tools/pokewalk")
set(pokewalk_dir "${CMAKE_CURRENT_BINARY_DIR}/pokewalk-build")
set(pokewalk_bin "${pokewalk_dir}/PokeWalk.bin")
add_custom_command(
    OUTPUT "${pokewalk_bin}" "${pokewalk_dir}/PokeWalk.elf"
    COMMAND "${pokewalk_python}" "${pokewalk_tools}/build_game.py"
            --build-dir "${CMAKE_CURRENT_BINARY_DIR}"
    DEPENDS "${pokewalk_tools}/build_game.py" "${pokewalk_tools}/badge-return.patch"
            "${CMAKE_CURRENT_SOURCE_DIR}/partitions.csv"
    COMMENT "Building the pinned PokeWalk application for the game partition"
    USES_TERMINAL VERBATIM)
add_custom_target(pokewalk_image ALL DEPENDS "${pokewalk_bin}" "${pokewalk_dir}/PokeWalk.elf")
esptool_py_flash_to_partition(flash pokewalk "${pokewalk_bin}")
add_dependencies(flash pokewalk_image)
add_dependencies(merge-bin pokewalk_image)
