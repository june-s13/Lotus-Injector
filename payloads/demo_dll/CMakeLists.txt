# ---------------------------------------------------------------------------
# lotus_demo_dll — a benign payload for verifying injection.
# ---------------------------------------------------------------------------
add_library(lotus_demo_dll SHARED
    dllmain.cpp
    ReflectiveLoader.cpp
    demo_dll.def
)

set_target_properties(lotus_demo_dll PROPERTIES
    OUTPUT_NAME "lotus_demo"
    FOLDER "lotus"
)

target_link_libraries(lotus_demo_dll PRIVATE user32)

# The reflective loader must be position-independent and free of compiler-
# inserted CRT calls / absolute-addressed security checks. Build that one
# translation unit with optimisations and guards off.
if(MSVC)
    set_source_files_properties(ReflectiveLoader.cpp PROPERTIES
        COMPILE_OPTIONS "/Od;/GS-;/guard:cf-")
endif()
