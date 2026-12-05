# This is the module CMakeLists for zmk-config-thumby.
# If the shield is selected, compile our custom behavior into the app.
if(CONFIG_ZMK_BEHAVIOR_SWIPE)
  target_sources(app PRIVATE src/swipe.c)
endif()
