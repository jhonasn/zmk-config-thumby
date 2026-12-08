zephyr_include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include)
target_sources_ifdef(CONFIG_ZMK_BEHAVIOR_SWIPE app PRIVATE src/swipe.c)
