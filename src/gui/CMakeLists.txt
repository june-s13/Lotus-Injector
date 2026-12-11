# ---------------------------------------------------------------------------
# lotus_gui — Dear ImGui + Direct3D 11 desktop front-end.
# ---------------------------------------------------------------------------
find_package(imgui CONFIG REQUIRED)

add_executable(lotus_gui WIN32
    main.cpp
    Application.cpp
    InjectorUI.cpp
    Theme.cpp
    resources/app.rc
)

target_include_directories(lotus_gui PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(lotus_gui PRIVATE
    lotus::core
    imgui::imgui
    d3d11
    dxgi
    dwmapi      # dark title bar
    comdlg32    # GetOpenFileName
)

set_target_properties(lotus_gui PROPERTIES
    OUTPUT_NAME "LotusInjector"
    FOLDER "lotus"
)

# Copy the demo DLL next to the GUI so the sample payload is ready to inject.
if(TARGET lotus_demo_dll)
    add_custom_command(TARGET lotus_gui POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:lotus_demo_dll> $<TARGET_FILE_DIR:lotus_gui>
        COMMENT "Staging demo payload next to LotusInjector.exe")
endif()
