#include "lotus/core/Config.hpp"

#include "lotus/core/InjectionMethod.hpp"
#include "lotus/core/StringUtils.hpp"

#include <fstream>
#include <nlohmann/json.hpp>
#include <shlobj.h>

#include <windows.h>

using nlohmann::json;

namespace lotus {
namespace {

std::string methodId(InjectionMethod method) {
    return std::string(describe(method).id);
}

InjectionMethod methodOrDefault(const std::string& id) {
    return methodFromId(id).value_or(InjectionMethod::CreateRemoteThread);
}

json optionsToJson(const InjectionOptions& o) {
    return json{{"eraseHeaders", o.eraseHeaders},
                {"callEntryPoint", o.callEntryPoint},
                {"timeoutMs", o.timeoutMs},
                {"postInjectDelayMs", o.postInjectDelayMs}};
}

InjectionOptions optionsFromJson(const json& j) {
    InjectionOptions o;
    o.eraseHeaders = j.value("eraseHeaders", o.eraseHeaders);
    o.callEntryPoint = j.value("callEntryPoint", o.callEntryPoint);
    o.timeoutMs = j.value("timeoutMs", o.timeoutMs);
    o.postInjectDelayMs = j.value("postInjectDelayMs", o.postInjectDelayMs);
    return o;
}

json profileToJson(const DllProfile& p) {
    return json{{"name", p.name},
                {"dllPaths", p.dllPaths},
                {"targetProcessName", p.targetProcessName},
                {"method", methodId(p.method)},
                {"options", optionsToJson(p.options)}};
}

DllProfile profileFromJson(const json& j) {
    DllProfile p;
    p.name = j.value("name", p.name);
    p.dllPaths = j.value("dllPaths", std::vector<std::string>{});
    p.targetProcessName = j.value("targetProcessName", std::string{});
    p.method = methodOrDefault(j.value("method", methodId(p.method)));
    if (j.contains("options")) {
        p.options = optionsFromJson(j.at("options"));
    }
    return p;
}

} // namespace

namespace config {

std::filesystem::path defaultDirectory() {
    PWSTR path = nullptr;
    std::filesystem::path base;
    if (SUCCEEDED(::SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path))) {
        base = path;
    }
    if (path) {
        ::CoTaskMemFree(path);
    }
    if (base.empty()) {
        base = std::filesystem::temp_directory_path();
    }
    return base / "LotusHat";
}

std::filesystem::path defaultFile() {
    return defaultDirectory() / "lotus-config.json";
}

std::string toJson(const Settings& s) {
    json root;
    root["$schema"] = "lotus-injector/config/v2";
    root["version"] = 2;

    auto& appearance = root["appearance"];
    appearance["themeName"] = s.themeName;
    appearance["customAccent"] = {
        s.customAccent[0], s.customAccent[1], s.customAccent[2], s.customAccent[3]};
    appearance["uiScale"] = s.uiScale;

    auto& behaviour = root["behaviour"];
    behaviour["closeAfterInject"] = s.closeAfterInject;
    behaviour["autoSelectArchBinary"] = s.autoSelectArchBinary;
    behaviour["confirmBeforeInject"] = s.confirmBeforeInject;
    behaviour["verboseLogging"] = s.verboseLogging;
    behaviour["lastDllDirectory"] = s.lastDllDirectory;

    root["safety"]["authorizationAccepted"] = s.authorizationAccepted;

    root["activeProfile"] = s.activeProfile;
    auto& profiles = root["profiles"];
    profiles = json::array();
    for (const auto& profile : s.profiles) {
        profiles.push_back(profileToJson(profile));
    }

    return root.dump(2);
}

Settings fromJson(std::string_view jsonText) {
    Settings s;
    const json root = json::parse(jsonText, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return s;
    }

    if (const auto it = root.find("appearance"); it != root.end()) {
        const auto& a = *it;
        s.themeName = a.value("themeName", s.themeName);
        s.uiScale = a.value("uiScale", s.uiScale);
        if (a.contains("customAccent") && a["customAccent"].is_array() &&
            a["customAccent"].size() == 4) {
            for (int i = 0; i < 4; ++i) {
                s.customAccent[i] = a["customAccent"][i].get<float>();
            }
        }
    }

    if (const auto it = root.find("behaviour"); it != root.end()) {
        const auto& b = *it;
        s.closeAfterInject = b.value("closeAfterInject", s.closeAfterInject);
        s.autoSelectArchBinary = b.value("autoSelectArchBinary", s.autoSelectArchBinary);
        s.confirmBeforeInject = b.value("confirmBeforeInject", s.confirmBeforeInject);
        s.verboseLogging = b.value("verboseLogging", s.verboseLogging);
        s.lastDllDirectory = b.value("lastDllDirectory", s.lastDllDirectory);
    }

    if (const auto it = root.find("safety"); it != root.end()) {
        s.authorizationAccepted = it->value("authorizationAccepted", false);
    }

    s.activeProfile = root.value("activeProfile", s.activeProfile);
    if (const auto it = root.find("profiles"); it != root.end() && it->is_array()) {
        for (const auto& profile : *it) {
            s.profiles.push_back(profileFromJson(profile));
        }
    }
    return s;
}

Settings load(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        return Settings{};
    }
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return fromJson(text);
}

bool save(const Settings& settings, const std::filesystem::path& file) {
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);

    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) {
        return false;
    }
    out << toJson(settings);
    return out.good();
}

} // namespace config
} // namespace lotus
