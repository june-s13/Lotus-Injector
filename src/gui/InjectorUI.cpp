#include "InjectorUI.hpp"

#include "lotus/core/InjectionMethod.hpp"
#include "lotus/core/Logger.hpp"
#include "lotus/core/StringUtils.hpp"
#include "lotus/core/Version.hpp"

#include <algorithm>
#include <commdlg.h>
#include <optional>

#include <windows.h>

#include "Application.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include "Theme.hpp"

namespace lotus::gui {
namespace {

ImVec4 levelColor(LogLevel level) {
    switch (level) {
        case LogLevel::Trace:
            return ImVec4(0.50f, 0.55f, 0.55f, 1.0f);
        case LogLevel::Debug:
            return ImVec4(0.55f, 0.80f, 0.90f, 1.0f);
        case LogLevel::Info:
            return ImVec4(0.85f, 0.90f, 0.88f, 1.0f);
        case LogLevel::Warn:
            return ImVec4(1.00f, 0.73f, 0.42f, 1.0f);
        case LogLevel::Error:
            return ImVec4(1.00f, 0.42f, 0.42f, 1.0f);
        case LogLevel::Critical:
            return ImVec4(1.00f, 0.35f, 0.60f, 1.0f);
    }
    return ImVec4(1, 1, 1, 1);
}

std::optional<std::string> openDllDialog(HWND owner, const std::string& initialDir) {
    wchar_t file[MAX_PATH] = L"";
    const std::wstring initial = str::widen(initialDir);

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = L"Dynamic-link libraries (*.dll)\0*.dll\0All files (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrInitialDir = initial.empty() ? nullptr : initial.c_str();
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

    if (::GetOpenFileNameW(&ofn)) {
        return str::narrow(file);
    }
    return std::nullopt;
}

void helpMarker(const char* text) {
    ImGui::TextDisabled("(?)");
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

} // namespace

InjectorUI::InjectorUI(Application& app, Settings settings, std::filesystem::path configPath)
    : app_(app), settings_(std::move(settings)), configPath_(std::move(configPath)) {
    if (!settings_.profiles.empty()) {
        const auto& name = settings_.activeProfile;
        const auto it = std::find_if(settings_.profiles.begin(),
                                     settings_.profiles.end(),
                                     [&](const DllProfile& p) { return p.name == name; });
        working_ = it != settings_.profiles.end() ? *it : settings_.profiles.front();
    }
    settings_.activeProfile = working_.name;
    refreshProcesses();
}

void InjectorUI::render() {
    ImGui::GetIO().FontGlobalScale = settings_.uiScale;
    if (themeDirty_) {
        refreshTheme();
        themeDirty_ = false;
    }

    collectResults();
    if (autoRefresh_ && ImGui::GetTime() - lastRefresh_ > 2.0) {
        refreshProcesses();
    }

    drawMenuBar();
    drawDockLayout();

    drawTargetPanel();
    drawPayloadAndMethodPanel();
    drawSettingsPanel();
    drawLogPanel();

    drawAuthorizationGate();
    drawAboutModal();
}

// ---------------------------------------------------------------------------
// Dock host + menu
// ---------------------------------------------------------------------------
void InjectorUI::drawDockLayout() {
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::SetNextWindowViewport(vp->ID);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoTitleBar |
                             ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus |
                             ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoBackground;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##LotusDockHost", nullptr, flags);
    ImGui::PopStyleVar(3);

    const ImGuiID dockId = ImGui::GetID("LotusDockSpace");
    ImGui::DockSpace(dockId, ImVec2(0, 0), ImGuiDockNodeFlags_PassthruCentralNode);

    if (!dockLayoutBuilt_) {
        dockLayoutBuilt_ = true;
        ImGui::DockBuilderRemoveNode(dockId);
        ImGui::DockBuilderAddNode(dockId, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dockId, vp->WorkSize);

        ImGuiID center = dockId;
        const ImGuiID left =
            ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.30f, nullptr, &center);
        const ImGuiID right =
            ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.32f, nullptr, &center);
        const ImGuiID bottom =
            ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.36f, nullptr, &center);

        ImGui::DockBuilderDockWindow("Target Process", left);
        ImGui::DockBuilderDockWindow("Payload & Method", center);
        ImGui::DockBuilderDockWindow("Settings & Profiles", right);
        ImGui::DockBuilderDockWindow("Activity Log", bottom);
        ImGui::DockBuilderFinish(dockId);
    }

    ImGui::End();
}

void InjectorUI::drawMenuBar() {
    if (!ImGui::BeginMainMenuBar()) {
        return;
    }
    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("Save settings")) {
            persist();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Exit")) {
            app_.requestClose();
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Target")) {
        if (ImGui::MenuItem("Refresh process list", "F5")) {
            refreshProcesses();
        }
        ImGui::MenuItem("Auto-refresh (2s)", nullptr, &autoRefresh_);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help")) {
        if (ImGui::MenuItem("About Lotus")) {
            showAbout_ = true;
        }
        ImGui::EndMenu();
    }

    // Right-aligned status.
    const std::string badge = std::string(toString(currentProcessArchitecture())) + " build  |  " +
                              std::string(Version::kString);
    const float width = ImGui::CalcTextSize(badge.c_str()).x;
    ImGui::SameLine(ImGui::GetWindowWidth() - width - 20.0f);
    ImGui::TextDisabled("%s", badge.c_str());
    ImGui::EndMainMenuBar();

    if (ImGui::IsKeyPressed(ImGuiKey_F5, false)) {
        refreshProcesses();
    }
}

// ---------------------------------------------------------------------------
// Target panel
// ---------------------------------------------------------------------------
void InjectorUI::drawTargetPanel() {
    if (!ImGui::Begin("Target Process")) {
        ImGui::End();
        return;
    }

    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint(
        "##filter", "Filter by name or PID...", processFilter_, sizeof(processFilter_));

    if (ImGui::Button("Refresh")) {
        refreshProcesses();
    }
    ImGui::SameLine();
    ImGui::Checkbox("Auto", &autoRefresh_);
    ImGui::SameLine();
    ImGui::TextDisabled("%zu processes", processes_.size());

    const std::string filter = processFilter_;
    const ImVec2 tableSize(0, -1);
    if (ImGui::BeginTable("procs",
                          3,
                          ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY |
                              ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp,
                          tableSize)) {
        ImGui::TableSetupColumn("PID", ImGuiTableColumnFlags_WidthFixed, 64.0f);
        ImGui::TableSetupColumn("Process");
        ImGui::TableSetupColumn("Arch", ImGuiTableColumnFlags_WidthFixed, 56.0f);
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();

        for (const auto& p : processes_) {
            if (!filter.empty()) {
                const bool matchName = str::icontains(p.name, filter);
                const bool matchPid = std::to_string(p.pid).find(filter) != std::string::npos;
                if (!matchName && !matchPid) {
                    continue;
                }
            }
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            const bool selected = (p.pid == selectedPid_);
            char label[32];
            std::snprintf(label, sizeof(label), "%u", p.pid);
            if (ImGui::Selectable(label, selected, ImGuiSelectableFlags_SpanAllColumns)) {
                selectedPid_ = p.pid;
                selectedName_ = p.name;
                selectedArch_ = p.arch;
            }
            ImGui::TableSetColumnIndex(1);
            if (p.accessible) {
                ImGui::TextUnformatted(p.name.c_str());
            } else {
                ImGui::TextDisabled("%s (no access)", p.name.c_str());
            }
            ImGui::TableSetColumnIndex(2);
            ImGui::TextDisabled("%s", std::string(toString(p.arch)).c_str());
        }
        ImGui::EndTable();
    }
    ImGui::End();
}

// ---------------------------------------------------------------------------
// Payload + method panel
// ---------------------------------------------------------------------------
void InjectorUI::drawPayloadAndMethodPanel() {
    if (!ImGui::Begin("Payload & Method")) {
        ImGui::End();
        return;
    }

    // Header.
    ImGui::TextColored(ImGui::GetStyleColorVec4(ImGuiCol_CheckMark), "Lotus Injector");
    ImGui::SameLine();
    ImGui::TextDisabled("%s", std::string(Version::kTagline).c_str());
    ImGui::Separator();

    // Selected target summary.
    if (selectedPid_) {
        ImGui::Text("Target: %s  (PID %u, %s)",
                    selectedName_.c_str(),
                    selectedPid_,
                    std::string(toString(selectedArch_)).c_str());
        if (settings_.autoSelectArchBinary && selectedArch_ != Architecture::Unknown &&
            selectedArch_ != currentProcessArchitecture()) {
            ImGui::TextColored(levelColor(LogLevel::Warn),
                               "[!] Target is %s; run the %s Lotus build to inject it.",
                               std::string(toString(selectedArch_)).c_str(),
                               std::string(toString(selectedArch_)).c_str());
        }
    } else {
        ImGui::TextDisabled("No target selected — pick a process on the left.");
    }

    ImGui::Dummy(ImVec2(0, 4));
    ImGui::SeparatorText("Payload DLLs");

    // DLL list.
    if (ImGui::BeginListBox("##dlls", ImVec2(-1, 120))) {
        for (int i = 0; i < static_cast<int>(working_.dllPaths.size()); ++i) {
            const bool selected = (i == selectedDll_);
            if (ImGui::Selectable(working_.dllPaths[i].c_str(), selected)) {
                selectedDll_ = i;
            }
        }
        ImGui::EndListBox();
    }

    if (ImGui::Button("Add DLL...")) {
        if (auto picked =
                openDllDialog(static_cast<HWND>(app_.nativeHandle()), settings_.lastDllDirectory)) {
            working_.dllPaths.push_back(*picked);
            settings_.lastDllDirectory =
                std::filesystem::path(str::widen(*picked)).parent_path().string();
            selectedDll_ = static_cast<int>(working_.dllPaths.size()) - 1;
            LOTUS_INFO("Added payload '{}'", *picked);
        }
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(selectedDll_ < 0);
    if (ImGui::Button("Remove")) {
        working_.dllPaths.erase(working_.dllPaths.begin() + selectedDll_);
        selectedDll_ = -1;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(working_.dllPaths.empty());
    if (ImGui::Button("Clear")) {
        working_.dllPaths.clear();
        selectedDll_ = -1;
    }
    ImGui::EndDisabled();

    ImGui::Dummy(ImVec2(0, 4));
    ImGui::SeparatorText("Injection Method");

    const MethodDescriptor& current = describe(working_.method);
    if (ImGui::BeginCombo("##method", std::string(current.name).c_str())) {
        for (const auto& descriptor : allMethods()) {
            const bool selected = descriptor.method == working_.method;
            if (ImGui::Selectable(std::string(descriptor.name).c_str(), selected)) {
                working_.method = descriptor.method;
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", std::string(descriptor.summary).c_str());
            }
        }
        ImGui::EndCombo();
    }
    ImGui::TextWrapped("%s", std::string(current.summary).c_str());
    if (current.needsGuiThread) {
        ImGui::TextColored(levelColor(LogLevel::Debug), "Requires the target to own a window.");
    }

    // Options.
    ImGui::Dummy(ImVec2(0, 4));
    ImGui::SeparatorText("Options");
    ImGui::Checkbox("Call DllMain (DLL_PROCESS_ATTACH)", &working_.options.callEntryPoint);
    ImGui::SameLine();
    helpMarker("Manual map / reflective only. Off maps the image without running its entry point.");

    ImGui::BeginDisabled(!current.manualMapping);
    ImGui::Checkbox("Erase PE headers after mapping", &working_.options.eraseHeaders);
    ImGui::EndDisabled();
    ImGui::SameLine();
    helpMarker("Manual map / reflective only. Zeroes the mapped PE header to frustrate casual "
               "memory scans. A research convenience, not real stealth.");

    int timeout = static_cast<int>(working_.options.timeoutMs);
    if (ImGui::SliderInt("Timeout (ms)", &timeout, 1000, 30000)) {
        working_.options.timeoutMs = static_cast<std::uint32_t>(timeout);
    }

    // Inject.
    ImGui::Dummy(ImVec2(0, 8));
    ImGui::BeginDisabled(!canInject());
    if (ImGui::Button(manager_.busy() ? "Injecting..." : "Inject", ImVec2(-1, 40))) {
        if (settings_.confirmBeforeInject) {
            ImGui::OpenPopup("Confirm injection");
        } else {
            submitInjections();
        }
    }
    ImGui::EndDisabled();

    if (manager_.busy()) {
        ImGui::Text("Working... %zu in queue", manager_.pending());
    }

    // Confirm modal.
    if (ImGui::BeginPopupModal("Confirm injection", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Inject %zu DLL(s) into %s (PID %u) using %s?",
                    working_.dllPaths.size(),
                    selectedName_.c_str(),
                    selectedPid_,
                    std::string(current.name).c_str());
        ImGui::Separator();
        if (ImGui::Button("Inject", ImVec2(120, 0))) {
            submitInjections();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 0))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // Status line.
    ImGui::Dummy(ImVec2(0, 4));
    ImGui::Separator();
    ImGui::TextColored(statusOk_ ? levelColor(LogLevel::Info) : levelColor(LogLevel::Error),
                       "%s",
                       statusText_.c_str());

    ImGui::End();
}

// ---------------------------------------------------------------------------
// Settings + profiles panel
// ---------------------------------------------------------------------------
void InjectorUI::drawSettingsPanel() {
    if (!ImGui::Begin("Settings & Profiles")) {
        ImGui::End();
        return;
    }

    ImGui::SeparatorText("Appearance");
    if (ImGui::BeginCombo("Theme", settings_.themeName.c_str())) {
        for (const auto name : themeNames()) {
            const std::string item(name);
            if (ImGui::Selectable(item.c_str(), settings_.themeName == item)) {
                settings_.themeName = item;
                themeDirty_ = true;
            }
        }
        ImGui::EndCombo();
    }
    if (settings_.themeName == "Custom") {
        if (ImGui::ColorEdit4("Accent",
                              settings_.customAccent,
                              ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar)) {
            themeDirty_ = true;
        }
    }
    ImGui::SliderFloat("UI scale", &settings_.uiScale, 0.8f, 1.6f, "%.2f");

    ImGui::SeparatorText("Behaviour");
    ImGui::Checkbox("Close after successful inject", &settings_.closeAfterInject);
    ImGui::Checkbox("Warn on architecture mismatch", &settings_.autoSelectArchBinary);
    ImGui::Checkbox("Confirm before injecting", &settings_.confirmBeforeInject);
    ImGui::Checkbox("Verbose logging", &settings_.verboseLogging);

    ImGui::SeparatorText("Profiles");
    ImGui::TextDisabled("Active: %s", working_.name.c_str());
    if (ImGui::BeginCombo("Load", working_.name.c_str())) {
        for (const auto& profile : settings_.profiles) {
            if (ImGui::Selectable(profile.name.c_str(), profile.name == working_.name)) {
                loadProfile(profile.name);
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::Button("Save to active")) {
        saveWorkingToActiveProfile();
        statusText_ = "Saved profile '" + working_.name + "'.";
        statusOk_ = true;
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(120);
    ImGui::InputTextWithHint("##newprofile", "New name", newProfileName_, sizeof(newProfileName_));
    ImGui::SameLine();
    if (ImGui::Button("Create") && newProfileName_[0] != '\0') {
        working_.name = newProfileName_;
        settings_.profiles.push_back(working_);
        settings_.activeProfile = working_.name;
        newProfileName_[0] = '\0';
    }

    ImGui::Dummy(ImVec2(0, 6));
    if (ImGui::Button("Save settings to disk", ImVec2(-1, 0))) {
        persist();
    }
    ImGui::TextDisabled("%s", configPath_.string().c_str());

    ImGui::End();
}

// ---------------------------------------------------------------------------
// Log panel
// ---------------------------------------------------------------------------
void InjectorUI::drawLogPanel() {
    if (!ImGui::Begin("Activity Log")) {
        ImGui::End();
        return;
    }

    ImGui::SetNextItemWidth(220);
    ImGui::InputTextWithHint("##logfilter", "Filter...", logFilter_, sizeof(logFilter_));
    ImGui::SameLine();
    ImGui::Checkbox("Auto-scroll", &logAutoScroll_);
    ImGui::SameLine();
    if (ImGui::Button("Clear")) {
        Logger::buffer().clear();
    }
    ImGui::Separator();

    if (ImGui::BeginChild("##logscroll", ImVec2(0, 0))) {
        const std::string filter = logFilter_;
        for (const auto& entry : Logger::buffer().snapshot()) {
            if (!filter.empty() && !str::icontains(entry.message, filter)) {
                continue;
            }
            ImGui::TextDisabled("%s", entry.timestamp.c_str());
            ImGui::SameLine();
            ImGui::TextColored(levelColor(entry.level), "%s", entry.message.c_str());
        }
        if (logAutoScroll_ && ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1.0f) {
            ImGui::SetScrollHereY(1.0f);
        }
    }
    ImGui::EndChild();
    ImGui::End();
}

// ---------------------------------------------------------------------------
// Modals
// ---------------------------------------------------------------------------
void InjectorUI::drawAuthorizationGate() {
    if (settings_.authorizationAccepted) {
        return;
    }
    ImGui::OpenPopup("Authorized use only");

    ImGui::SetNextWindowSize(ImVec2(520, 0));
    if (ImGui::BeginPopupModal("Authorized use only", nullptr, ImGuiWindowFlags_NoMove)) {
        ImGui::TextWrapped(
            "Lotus Injector is a security-research tool. DLL injection is a dual-use technique: "
            "use it only on systems you own or are explicitly authorized to test.");
        ImGui::Spacing();
        ImGui::TextWrapped(
            "Running it against software or systems you are not authorized to test may be "
            "illegal and may violate that software's terms of service. You are responsible for "
            "how you use it. Every injection is written to the local audit log.");
        ImGui::Spacing();
        static bool acknowledged = false;
        ImGui::Checkbox("I will only use Lotus on systems I own or am authorized to test.",
                        &acknowledged);
        ImGui::Separator();
        ImGui::BeginDisabled(!acknowledged);
        if (ImGui::Button("I understand — continue", ImVec2(220, 0))) {
            settings_.authorizationAccepted = true;
            persist();
            LOTUS_INFO("Authorization acknowledged by user");
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Exit", ImVec2(100, 0))) {
            app_.requestClose();
        }
        ImGui::EndPopup();
    }
}

void InjectorUI::drawAboutModal() {
    if (showAbout_) {
        ImGui::OpenPopup("About Lotus");
        showAbout_ = false;
    }
    if (ImGui::BeginPopupModal("About Lotus", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Lotus Injector %s - \"%s\"",
                    std::string(Version::kString).c_str(),
                    std::string(Version::kCodename).c_str());
        ImGui::TextDisabled("%s", std::string(Version::kTagline).c_str());
        ImGui::Separator();
        ImGui::TextWrapped(
            "A modern, ground-up rewrite of a 2024 college project: a C++ DLL injection "
            "framework for authorized penetration testing and malware-analysis research.");
        ImGui::Spacing();
        ImGui::TextDisabled("%zu injection methods available.", allMethods().size());
        ImGui::Separator();
        if (ImGui::Button("Close", ImVec2(120, 0))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

// ---------------------------------------------------------------------------
// Logic
// ---------------------------------------------------------------------------
bool InjectorUI::canInject() const {
    return settings_.authorizationAccepted && selectedPid_ != 0 && !working_.dllPaths.empty() &&
           !manager_.busy();
}

void InjectorUI::refreshProcesses() {
    processes_ = process::enumerate();
    lastRefresh_ = ImGui::GetTime();
}

void InjectorUI::submitInjections() {
    if (!canInject()) {
        return;
    }
    for (const auto& dll : working_.dllPaths) {
        InjectionRequest request;
        request.pid = selectedPid_;
        request.dllPath = dll;
        request.method = working_.method;
        request.options = working_.options;
        manager_.submit(std::move(request));
    }
    working_.targetProcessName = selectedName_;
    statusText_ = "Queued " + std::to_string(working_.dllPaths.size()) + " injection(s) into " +
                  selectedName_ + ".";
    statusOk_ = true;
}

void InjectorUI::collectResults() {
    for (auto& done : manager_.drain()) {
        statusOk_ = done.result.success;
        statusText_ =
            done.result.message + " (" + std::to_string(done.result.elapsed.count()) + " ms)";
        history_.insert(history_.begin(), done);
        if (history_.size() > 50) {
            history_.pop_back();
        }
        if (done.result.success && settings_.closeAfterInject) {
            app_.requestClose();
        }
    }
}

void InjectorUI::loadProfile(const std::string& name) {
    const auto it = std::find_if(settings_.profiles.begin(),
                                 settings_.profiles.end(),
                                 [&](const DllProfile& p) { return p.name == name; });
    if (it != settings_.profiles.end()) {
        working_ = *it;
        settings_.activeProfile = name;
        selectedDll_ = -1;
    }
}

void InjectorUI::saveWorkingToActiveProfile() {
    const auto it = std::find_if(settings_.profiles.begin(),
                                 settings_.profiles.end(),
                                 [&](const DllProfile& p) { return p.name == working_.name; });
    if (it != settings_.profiles.end()) {
        *it = working_;
    } else {
        settings_.profiles.push_back(working_);
    }
    settings_.activeProfile = working_.name;
}

void InjectorUI::refreshTheme() {
    gui::applyTheme(settings_.themeName, settings_.customAccent);
}

void InjectorUI::persist() {
    saveWorkingToActiveProfile();
    if (config::save(settings_, configPath_)) {
        statusText_ = "Settings saved.";
        statusOk_ = true;
        LOTUS_INFO("Settings saved to {}", configPath_.string());
    } else {
        statusText_ = "Failed to save settings.";
        statusOk_ = false;
    }
}

} // namespace lotus::gui
