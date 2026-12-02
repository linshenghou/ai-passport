cmake_minimum_required(VERSION 3.16)
project(turntable_preview C CXX ASM)

if(NOT DEFINED TURNTABLE_LVGL_SOURCE)
    set(TURNTABLE_LVGL_SOURCE "${CMAKE_CURRENT_LIST_DIR}/../../managed_components/lvgl__lvgl")
endif()
if(NOT EXISTS "${TURNTABLE_LVGL_SOURCE}/lvgl.h")
    message(FATAL_ERROR "Provide -DTURNTABLE_LVGL_SOURCE=/path/to/lvgl-9.5.0")
endif()
set(LV_BUILD_CONF_PATH "${CMAKE_CURRENT_LIST_DIR}/lv_conf.h" CACHE PATH "" FORCE)
set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_USE_THORVG_INTERNAL OFF CACHE BOOL "" FORCE)
add_subdirectory("${TURNTABLE_LVGL_SOURCE}" "lvgl")

add_executable(turntable_preview preview.c
    ../../main/turntable_ui.c ../../main/turntable_state.c ../../main/turntable_assets.c
    ../../main/poke_brand_assets.c
    ../../main/turntable_decoder.c
    ../../components/bsp/src/bsp_display_rounding.c)
target_include_directories(turntable_preview PRIVATE
    ../../main ../../components/bsp/include ../../components/bsp/src)
target_link_libraries(turntable_preview PRIVATE lvgl m)
target_compile_features(turntable_preview PRIVATE c_std_11)

set(turntable_target turntable_preview)
include("${CMAKE_CURRENT_LIST_DIR}/../../main/turntable_frames.cmake")
target_compile_definitions(turntable_preview PRIVATE
    WAVE_REFERENCE_PATH="${turntable_asset_dir}/turntable.rgb565"
    HEART_REFERENCE_PATH="${turntable_asset_dir}/heart.rgb565"
    PULSE_REFERENCE_PATH="${turntable_asset_dir}/pulse.rgb565"
    PROFILE_REFERENCE_PATH="${POKE_PROFILE_FILE}"
    CONTACT_REFERENCE_PATH="${POKE_CONTACT_FILE}")
