# ---------------------------------------------------------------------------
# LotusHatCore.dll — the native C ABI the C# WPF shell loads via P/Invoke.
# The whole C++ engine (lotus_core, static) is linked in, so this one DLL is
# self-contained: ship it next to the shell.
# ---------------------------------------------------------------------------
add_library(lotushat_capi SHARED
    src/lotus_capi.cpp
)

add_library(lotus::capi ALIAS lotushat_capi)

target_include_directories(lotushat_capi
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_definitions(lotushat_capi PRIVATE LOTUSHAT_CAPI_BUILD)

target_link_libraries(lotushat_capi PRIVATE lotus::core)

set_target_properties(lotushat_capi PROPERTIES
    OUTPUT_NAME "LotusHatCore"
    FOLDER "lotus"
)

# Ship the C header alongside the DLL for anyone binding from another language.
install(FILES include/lotushat/lotushat.h DESTINATION include/lotushat)
install(TARGETS lotushat_capi RUNTIME DESTINATION bin)
