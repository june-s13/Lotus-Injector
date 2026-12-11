#pragma once

#include <string_view>
#include <vector>

namespace lotus::gui {

/// Built-in theme identifiers (plus "Custom", which uses the saved accent).
[[nodiscard]] std::vector<std::string_view> themeNames();

/// Apply an ImGui style by name. `accent` is an RGBA array used by the "Custom"
/// theme (and as the accent tint elsewhere). Unknown names fall back to Lotus.
void applyTheme(std::string_view name, const float accent[4]);

} // namespace lotus::gui
