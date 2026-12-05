if(CONFIG_ZMK_BEHAVIOR_SWIPE AND NOT THUMBY_SWIPE_ADDED)
  set(THUMBY_SWIPE_ADDED TRUE CACHE BOOL "thumby swipe added" FORCE)
  target_sources(app PRIVATE src/swipe.c)
endif()
