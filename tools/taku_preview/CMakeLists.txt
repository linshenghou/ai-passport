cmake_minimum_required(VERSION 3.16)
project(taku_preview C CXX ASM)

if(NOT DEFINED TAKU_LVGL_SOURCE)
    set(TAKU_LVGL_SOURCE "${CMAKE_CURRENT_LIST_DIR}/../../managed_components/lvgl__lvgl")
endif()
if(NOT EXISTS "${TAKU_LVGL_SOURCE}/lvgl.h")
    message(FATAL_ERROR "Provide -DTAKU_LVGL_SOURCE=/path/to/lvgl-9.5.0")
endif()
set(LV_BUILD_CONF_PATH "${CMAKE_CURRENT_LIST_DIR}/lv_conf.h" CACHE PATH "" FORCE)
set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_USE_THORVG_INTERNAL OFF CACHE BOOL "" FORCE)
add_subdirectory("${TAKU_LVGL_SOURCE}" "lvgl")

get_filename_component(TAKU_FRAME_FILE
    "${CMAKE_CURRENT_LIST_DIR}/../../assets/images/taku/turntable.rgb565" ABSOLUTE)
configure_file(frames.S.in "${CMAKE_CURRENT_BINARY_DIR}/frames.S" @ONLY)
set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/frames.S"
    PROPERTIES OBJECT_DEPENDS "${TAKU_FRAME_FILE}")
add_executable(taku_preview preview.c
    ../../main/taku_ui.c ../../main/taku_state.c ../../main/taku_assets.c
    "${CMAKE_CURRENT_BINARY_DIR}/frames.S"
    ../../components/bsp/src/bsp_display_rounding.c)
target_include_directories(taku_preview PRIVATE
    ../../main ../../components/bsp/src)
target_link_libraries(taku_preview PRIVATE lvgl m)
target_compile_features(taku_preview PRIVATE c_std_11)
