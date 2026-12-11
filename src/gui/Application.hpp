#pragma once

#include <functional>

namespace lotus::gui {

/// Owns the native window, the Direct3D 11 device, and the Dear ImGui backend.
///
/// Rendering is pull-based: the caller passes a per-frame callback to run(),
/// which fires once per frame between ImGui's NewFrame and Render. Keeping all
/// the Win32/D3D plumbing here means InjectorUI only ever talks to ImGui.
class Application {
public:
    Application() = default;
    ~Application();

    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    /// Create the window and graphics device. Returns false on failure.
    [[nodiscard]] bool initialize(const wchar_t* title, int width, int height);

    /// Enter the message/render loop until the window is closed. `onFrame` draws
    /// the UI each frame.
    void run(const std::function<void()>& onFrame);

    /// Explicitly tear everything down (also done by the destructor).
    void shutdown();

    /// Signal the loop to exit (e.g. from a "close after inject" setting).
    void requestClose();

    /// Native HWND, as void* so headers stay Win32-free.
    [[nodiscard]] void* nativeHandle() const;

private:
    bool initialized_ = false;
};

} // namespace lotus::gui
