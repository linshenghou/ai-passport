idf_component_register(
    SRCS "main.c" "turntable_state.c" "turntable_ui.c" "turntable_assets.c" "turntable_decoder.c" "poke_brand_assets.c"
    INCLUDE_DIRS "."
    REQUIRES bsp esp_hw_support esp_timer app_update
)

# IDF first includes this file in script mode to collect dependencies. Binary
# generation and target mutation belong only to the real configure phase.
if(CMAKE_BUILD_EARLY_EXPANSION)
    return()
endif()
set(turntable_target ${COMPONENT_LIB})
include("${CMAKE_CURRENT_LIST_DIR}/turntable_frames.cmake")
