zephyr_include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include)
target_sources_ifdef(
    CONFIG_THUMBY_KSCAN_GESTURE
    app
    PRIVATE
    src/kscan_thumby.c
)
