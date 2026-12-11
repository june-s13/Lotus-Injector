# ---------------------------------------------------------------------------
# lotus_core — the injection engine. No UI dependencies.
# ---------------------------------------------------------------------------
find_package(spdlog CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

add_library(lotus_core STATIC
    src/StringUtils.cpp
    src/Logger.cpp
    src/Process.cpp
    src/Config.cpp
    src/InjectionMethod.cpp
    src/InjectionManager.cpp
    src/pe/PeImage.cpp
    src/methods/InjectorCommon.cpp
    src/methods/CreateRemoteThreadInjector.cpp
    src/methods/NtCreateThreadExInjector.cpp
    src/methods/QueueUserApcInjector.cpp
    src/methods/SetWindowsHookInjector.cpp
    src/methods/ThreadHijackInjector.cpp
    src/methods/ManualMapInjector.cpp
    src/methods/ReflectiveInjector.cpp
)

add_library(lotus::core ALIAS lotus_core)

target_include_directories(lotus_core
    PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_features(lotus_core PUBLIC cxx_std_20)

target_link_libraries(lotus_core
    PUBLIC
        spdlog::spdlog
        nlohmann_json::nlohmann_json
    PRIVATE
        user32     # SetWindowsHookEx, EnumWindows, PostThreadMessage
        psapi      # module enumeration / image path
        shell32    # SHGetKnownFolderPath
        ole32      # CoTaskMemFree
        advapi32
)

# SPDLOG_ACTIVE_LEVEL gates the SPDLOG_* macros at compile time.
target_compile_definitions(lotus_core PUBLIC
    SPDLOG_ACTIVE_LEVEL=SPDLOG_LEVEL_TRACE
)

set_target_properties(lotus_core PROPERTIES FOLDER "lotus")
