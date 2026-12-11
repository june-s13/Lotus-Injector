#pragma once

#include "lotus/core/Config.hpp"
#include "lotus/core/InjectionManager.hpp"
#include "lotus/core/Process.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace lotus::gui {

class Application;

/// The whole Lotus UI. One instance lives for the app's lifetime; render() is
/// called once per frame by Application::run().
class InjectorUI {
public:
    InjectorUI(Application& app, Settings settings, std::filesystem::path configPath);

    /// Draw one frame of UI.
    void render();

    /// Persist settings (called on shutdown).
    void persist();

private:
    void drawMenuBar();
    void drawAuthorizationGate();
    void drawTargetPanel();
    void drawPayloadAndMethodPanel();
    void drawSettingsPanel();
    void drawLogPanel();
    void drawAboutModal();
    void drawDockLayout();

    void refreshProcesses();
    void submitInjections();
    void collectResults();

    void loadProfile(const std::string& name);
    void saveWorkingToActiveProfile();
    void refreshTheme();

    [[nodiscard]] bool canInject() const;

    Application& app_;
    Settings settings_;
    std::filesystem::path configPath_;
    InjectionManager manager_;

    // Target selection.
    std::vector<ProcessInfo> processes_;
    double lastRefresh_ = -1.0;
    bool autoRefresh_ = false;
    char processFilter_[128] = "";
    std::uint32_t selectedPid_ = 0;
    std::string selectedName_;
    Architecture selectedArch_ = Architecture::Unknown;

    // The payload/method being edited (mirrors the active profile).
    DllProfile working_;
    int selectedDll_ = -1;

    // Log view.
    bool logAutoScroll_ = true;
    char logFilter_[128] = "";

    // Feedback.
    std::string statusText_ = "Ready.";
    bool statusOk_ = true;
    std::vector<CompletedInjection> history_;

    // Modals / one-shot state.
    bool showAbout_ = false;
    bool themeDirty_ = true;
    bool dockLayoutBuilt_ = false;
    char newProfileName_[64] = "";
};

} // namespace lotus::gui
