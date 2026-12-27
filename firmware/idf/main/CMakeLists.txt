if(NOT CMAKE_SCRIPT_MODE_FILE)
  set_source_files_properties(main.cpp ai.cpp webserver.cpp PROPERTIES COMPILE_OPTIONS "-fexceptions")
  set_source_files_properties(
      assist.cpp behavior.cpp confirm.cpp intent.cpp ota.cpp overlay.cpp
      portal.cpp remote.cpp thermal.cpp weather_net.cpp
      PROPERTIES COMPILE_OPTIONS "-fno-exceptions")
endif()

idf_component_register(
    SRCS
        "main.cpp"
        "config.c"
        "display.c"
        "audio.c"
        "net.c"
        "portal.cpp"
        "webserver.cpp"
        "ai.cpp"
        "intent.cpp"
        "confirm.cpp"
        "assist.cpp"
        "weather_net.cpp"
        "cam.c"
        "thermal.cpp"
        "behavior.cpp"
        "overlay.cpp"
        "ota.cpp"
        "remote.cpp"
    INCLUDE_DIRS "."
)
