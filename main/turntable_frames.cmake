# Both builds generate their own pack so a desktop and firmware build can run together.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
get_filename_component(turntable_asset_dir "${CMAKE_CURRENT_LIST_DIR}/../assets/images/body1014" ABSOLUTE)
set(turntable_packer "${CMAKE_CURRENT_LIST_DIR}/../tools/body1014/pack_strips.py")
set(TURNTABLE_FRAME_FILE "${CMAKE_CURRENT_BINARY_DIR}/turntable.strips.bin")
set(turntable_index "${CMAKE_CURRENT_BINARY_DIR}/turntable.strips.inc")
set(TURNTABLE_AZIMUTH_FILE "${turntable_asset_dir}/azimuth.u16le")
get_filename_component(poke_card_dir "${CMAKE_CURRENT_LIST_DIR}/../assets/private/poke_card" ABSOLUTE)
set(POKE_PROFILE_FILE "${poke_card_dir}/home.rgb565")
set(POKE_CONTACT_FILE "${poke_card_dir}/contact.rgb565")
function(check_card_size card height)
    if(NOT EXISTS "${card}")
        message(FATAL_ERROR "Generate the local badge images with tools/poke_card/pack.py before building")
    endif()
    file(SIZE "${card}" card_bytes)
    math(EXPR expected_bytes "240 * ${height} * 2")
    if(NOT card_bytes EQUAL expected_bytes)
        message(FATAL_ERROR "${card} must be a 240 x ${height} RGB565 image")
    endif()
endfunction()
check_card_size("${POKE_PROFILE_FILE}" 284)
check_card_size("${POKE_CONTACT_FILE}" 244)
file(SIZE "${TURNTABLE_AZIMUTH_FILE}" azimuth_bytes)
if(NOT azimuth_bytes EQUAL 288)
    message(FATAL_ERROR "Expected one 16-bit camera angle per wave frame")
endif()

add_custom_command(
    OUTPUT "${TURNTABLE_FRAME_FILE}" "${turntable_index}"
    COMMAND "${Python3_EXECUTABLE}" "${turntable_packer}"
            --assets "${turntable_asset_dir}" --output-dir "${CMAKE_CURRENT_BINARY_DIR}"
    DEPENDS "${turntable_packer}" "${turntable_asset_dir}/manifest.json"
            "${turntable_asset_dir}/turntable.tiles.rgb565" "${turntable_asset_dir}/turntable.tiles.inc"
            "${turntable_asset_dir}/heart.rgb565" "${turntable_asset_dir}/pulse.rgb565"
    COMMENT "Packing lossless RGB565 animation strips"
    VERBATIM
)
set(turntable_asm "${CMAKE_CURRENT_BINARY_DIR}/turntable_frames.S")
configure_file("${CMAKE_CURRENT_LIST_DIR}/turntable_frames.S.in" "${turntable_asm}" @ONLY)
set_source_files_properties("${turntable_asm}" PROPERTIES
    OBJECT_DEPENDS "${TURNTABLE_FRAME_FILE};${TURNTABLE_AZIMUTH_FILE};${POKE_PROFILE_FILE};${POKE_CONTACT_FILE}")
target_sources(${turntable_target} PRIVATE "${turntable_asm}" "${turntable_index}")
target_include_directories(${turntable_target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
