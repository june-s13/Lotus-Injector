#include "Theme.hpp"

#include <array>

#include "imgui.h"

namespace lotus::gui {
namespace {

ImVec4 rgb(int r, int g, int b, float a = 1.0f) {
    return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a);
}

ImVec4 mix(const ImVec4& a, const ImVec4& b, float t) {
    return ImVec4(
        a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
}

/// Shared geometry: soft rounded, generous spacing — the "tranquil" feel.
void applyShape(ImGuiStyle& style) {
    style.WindowRounding = 8.0f;
    style.ChildRounding = 8.0f;
    style.FrameRounding = 6.0f;
    style.PopupRounding = 6.0f;
    style.ScrollbarRounding = 8.0f;
    style.GrabRounding = 6.0f;
    style.TabRounding = 6.0f;
    style.WindowPadding = ImVec2(14, 14);
    style.FramePadding = ImVec2(10, 6);
    style.ItemSpacing = ImVec2(10, 8);
    style.ItemInnerSpacing = ImVec2(8, 6);
    style.ScrollbarSize = 12.0f;
    style.GrabMinSize = 10.0f;
    style.WindowBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.WindowTitleAlign = ImVec2(0.5f, 0.5f);
}

/// Core palette shared by the dark themes; `bg`, `panel`, `text`, `accent`,
/// `accentHover` drive everything else.
void paintDark(
    ImVec4 bg, ImVec4 panel, ImVec4 text, ImVec4 accent, ImVec4 accentHover, ImVec4 muted) {
    ImGuiStyle& style = ImGui::GetStyle();
    applyShape(style);
    ImVec4* c = style.Colors;

    c[ImGuiCol_Text] = text;
    c[ImGuiCol_TextDisabled] = muted;
    c[ImGuiCol_WindowBg] = bg;
    c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_PopupBg] = mix(bg, panel, 0.5f);
    c[ImGuiCol_Border] = mix(panel, text, 0.08f);
    c[ImGuiCol_FrameBg] = panel;
    c[ImGuiCol_FrameBgHovered] = mix(panel, accent, 0.30f);
    c[ImGuiCol_FrameBgActive] = mix(panel, accent, 0.45f);
    c[ImGuiCol_TitleBg] = mix(bg, panel, 0.4f);
    c[ImGuiCol_TitleBgActive] = mix(bg, accent, 0.25f);
    c[ImGuiCol_TitleBgCollapsed] = bg;
    c[ImGuiCol_MenuBarBg] = mix(bg, panel, 0.6f);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab] = mix(panel, text, 0.15f);
    c[ImGuiCol_ScrollbarGrabHovered] = accent;
    c[ImGuiCol_ScrollbarGrabActive] = accentHover;
    c[ImGuiCol_CheckMark] = accent;
    c[ImGuiCol_SliderGrab] = accent;
    c[ImGuiCol_SliderGrabActive] = accentHover;
    c[ImGuiCol_Button] = mix(panel, accent, 0.20f);
    c[ImGuiCol_ButtonHovered] = accent;
    c[ImGuiCol_ButtonActive] = accentHover;
    c[ImGuiCol_Header] = mix(panel, accent, 0.30f);
    c[ImGuiCol_HeaderHovered] = mix(panel, accent, 0.45f);
    c[ImGuiCol_HeaderActive] = accent;
    c[ImGuiCol_Separator] = mix(panel, text, 0.10f);
    c[ImGuiCol_SeparatorHovered] = accent;
    c[ImGuiCol_SeparatorActive] = accentHover;
    c[ImGuiCol_ResizeGrip] = mix(panel, accent, 0.20f);
    c[ImGuiCol_ResizeGripHovered] = accent;
    c[ImGuiCol_ResizeGripActive] = accentHover;
    c[ImGuiCol_Tab] = mix(bg, panel, 0.6f);
    c[ImGuiCol_TabHovered] = accent;
    c[ImGuiCol_TabActive] = mix(panel, accent, 0.35f);
    c[ImGuiCol_TabUnfocused] = mix(bg, panel, 0.4f);
    c[ImGuiCol_TabUnfocusedActive] = mix(panel, accent, 0.20f);
    c[ImGuiCol_TextSelectedBg] = mix(accent, bg, 0.5f);
    c[ImGuiCol_DockingPreview] = mix(accent, bg, 0.3f);
    c[ImGuiCol_DockingEmptyBg] = bg;
}

} // namespace

std::vector<std::string_view> themeNames() {
    return {"Lotus", "Dracula", "Light", "Custom"};
}

void applyTheme(std::string_view name, const float accent[4]) {
    if (name == "Dracula") {
        // The original Lotus 1.x palette, preserved.
        paintDark(/*bg*/ rgb(40, 42, 54),
                  /*panel*/ rgb(68, 71, 90),
                  /*text*/ rgb(248, 248, 242),
                  /*accent*/ rgb(189, 147, 249),
                  /*accentHover*/ rgb(255, 121, 198),
                  /*muted*/ rgb(98, 114, 164));
        return;
    }
    if (name == "Light") {
        ImGuiStyle& style = ImGui::GetStyle();
        applyShape(style);
        ImGui::StyleColorsLight();
        const ImVec4 a = rgb(124, 92, 212);
        style.Colors[ImGuiCol_CheckMark] = a;
        style.Colors[ImGuiCol_SliderGrab] = a;
        style.Colors[ImGuiCol_ButtonHovered] = mix(rgb(230, 230, 236), a, 0.6f);
        style.Colors[ImGuiCol_Header] = mix(rgb(230, 230, 236), a, 0.4f);
        style.Colors[ImGuiCol_TabActive] = mix(rgb(230, 230, 236), a, 0.4f);
        return;
    }
    if (name == "Custom") {
        const ImVec4 a(accent[0], accent[1], accent[2], accent[3]);
        paintDark(rgb(24, 26, 32),
                  rgb(38, 42, 52),
                  rgb(232, 234, 240),
                  a,
                  mix(a, rgb(255, 255, 255), 0.25f),
                  rgb(120, 128, 140));
        return;
    }

    // Default: "Lotus" — a calm charcoal base with jade + lotus-pink accents.
    paintDark(/*bg*/ rgb(22, 27, 30),
              /*panel*/ rgb(33, 42, 46),
              /*text*/ rgb(226, 236, 233),
              /*accent*/ rgb(86, 196, 152),       // jade
              /*accentHover*/ rgb(236, 140, 180), // lotus pink
              /*muted*/ rgb(110, 130, 126));
}

} // namespace lotus::gui
