#include "lotus/core/Config.hpp"
#include "lotus/core/Logger.hpp"
#include "lotus/core/Version.hpp"

#include <windows.h>

#include "Application.hpp"
#include "InjectorUI.hpp"

using namespace lotus;

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    const auto directory = config::defaultDirectory();
    Settings settings = config::load(config::defaultFile());

    Logger::init(directory / "logs", settings.verboseLogging);
    LOTUS_INFO("Lotus Injector {} \"{}\" starting ({} build)",
               Version::kString,
               Version::kCodename,
               toString(currentProcessArchitecture()));

    gui::Application app;
    if (!app.initialize(L"Lotus Injector", 1180, 740)) {
        ::MessageBoxW(nullptr,
                      L"Could not create the window or Direct3D 11 device.\n"
                      L"A GPU/driver with D3D11 support is required.",
                      L"Lotus Injector",
                      MB_ICONERROR | MB_OK);
        Logger::shutdown();
        return 1;
    }

    {
        gui::InjectorUI ui(app, std::move(settings), config::defaultFile());
        app.run([&ui] { ui.render(); });
        ui.persist();
    }

    LOTUS_INFO("Lotus Injector shutting down");
    Logger::shutdown();
    return 0;
}
