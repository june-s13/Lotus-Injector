#pragma once

#include "lotus/core/Injector.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace lotus {

/// A saved, reusable injection setup: one or more DLLs plus how and where to
/// inject them. This is the "Customizability" the original project listed as a
/// to-do — persisted across runs.
struct DllProfile {
    std::string name = "Default";
    std::vector<std::string> dllPaths;
    std::string targetProcessName; ///< e.g. "notepad.exe" (matched at inject time).
    InjectionMethod method = InjectionMethod::CreateRemoteThread;
    InjectionOptions options;
};

/// All persisted application state.
struct Settings {
    // --- Appearance ---
    std::string themeName = "Lotus"; ///< "Lotus", "Dracula", "Light", or "Custom".
    float customAccent[4] = {0.74f, 0.58f, 0.98f, 1.0f}; ///< Dracula purple by default.
    float uiScale = 1.0f;

    // --- Behaviour ---
    bool closeAfterInject = false;
    bool autoSelectArchBinary = true; ///< Warn when target arch != injector arch.
    bool confirmBeforeInject = false;
    bool verboseLogging = false;
    std::string lastDllDirectory;

    // --- Safety / audit ---
    bool authorizationAccepted = false; ///< First-run acceptable-use gate.

    // --- Saved profiles ---
    std::vector<DllProfile> profiles;
    std::string activeProfile;
};

namespace config {

/// Directory where config and logs live: %LOCALAPPDATA%\LotusInjector\.
[[nodiscard]] std::filesystem::path defaultDirectory();

/// Full path to the config file inside defaultDirectory().
[[nodiscard]] std::filesystem::path defaultFile();

/// Load settings from `file`. Missing or corrupt files yield defaults (never
/// throws) so the app always starts.
[[nodiscard]] Settings load(const std::filesystem::path& file);

/// Persist settings to `file`, creating parent directories. Returns false on
/// I/O error.
[[nodiscard]] bool save(const Settings& settings, const std::filesystem::path& file);

/// Serialise settings to a JSON string (exposed for tests and export).
[[nodiscard]] std::string toJson(const Settings& settings);

/// Parse settings from a JSON string; returns defaults on error.
[[nodiscard]] Settings fromJson(std::string_view json);

} // namespace config
} // namespace lotus
