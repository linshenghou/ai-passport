idf_component_register(
    SRCS "main.c" "taku_state.c" "taku_ui.c" "taku_assets.c"
    INCLUDE_DIRS "."
    REQUIRES bsp esp_hw_support esp_timer
)

# IDF first includes this file in script mode to collect dependencies. Binary
# generation and target mutation belong only to the real configure phase.
if(CMAKE_BUILD_EARLY_EXPANSION)
    return()
endif()
set(TAKU_FRAME_FILE "${CMAKE_CURRENT_LIST_DIR}/../assets/images/taku/turntable.rgb565")
if(NOT EXISTS "${TAKU_FRAME_FILE}")
    message(FATAL_ERROR "Missing Taku turntable: generate assets with tools/taku before building")
endif()
file(SIZE "${TAKU_FRAME_FILE}" TAKU_FRAME_FILE_SIZE)
if(NOT TAKU_FRAME_FILE_SIZE EQUAL 4976640)
    message(FATAL_ERROR "Taku turntable must contain 72 x 160 x 216 RGB565 frames (4976640 bytes)")
endif()
configure_file("${CMAKE_CURRENT_LIST_DIR}/taku_frames.S.in"
               "${CMAKE_CURRENT_BINARY_DIR}/taku_frames.S" @ONLY)
set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/taku_frames.S"
    PROPERTIES OBJECT_DEPENDS "${TAKU_FRAME_FILE}")

target_sources(${COMPONENT_LIB} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/taku_frames.S")
