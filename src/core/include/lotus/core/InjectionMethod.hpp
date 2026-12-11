#pragma once

#include <optional>
#include <span>
#include <string_view>

namespace lotus {

/// The set of DLL injection techniques Lotus implements.
///
/// Every one of these *loads a DLL into a running process* using documented
/// Win32/NT primitives and privileges the operator already holds. Techniques
/// that replace or masquerade a whole process image (process hollowing,
/// doppelgänging) are deliberately excluded — see SECURITY.md.
enum class InjectionMethod {
    CreateRemoteThread, ///< Classic: CreateRemoteThread -> LoadLibraryW.
    NtCreateThreadEx,   ///< LoadLibraryW via the lower-level NT thread call.
    QueueUserApc,       ///< Queue an APC that calls LoadLibraryW.
    SetWindowsHook,     ///< SetWindowsHookEx into a GUI thread.
    ThreadHijack,       ///< Redirect an existing thread to a stub (SetThreadContext).
    ManualMap,          ///< Map the PE ourselves — no LoadLibrary, no module entry.
    ReflectiveLoader,   ///< Invoke a ReflectiveLoader export inside the target.
};

/// Static metadata describing a method, used by the UI, CLI, and docs.
struct MethodDescriptor {
    InjectionMethod method;
    std::string_view id;      ///< Stable identifier for CLI/config ("create-remote-thread").
    std::string_view name;    ///< Human-friendly display name.
    std::string_view summary; ///< One-line description.
    bool manualMapping;       ///< True if the DLL is mapped by us (no loader/module entry).
    bool needsGuiThread;      ///< True if the target must own a GUI message queue.
};

/// All methods, in display order.
[[nodiscard]] std::span<const MethodDescriptor> allMethods();

/// Metadata for a single method.
[[nodiscard]] const MethodDescriptor& describe(InjectionMethod method);

/// Parse a stable id (as in `describe().id`) back into a method.
[[nodiscard]] std::optional<InjectionMethod> methodFromId(std::string_view id);

} // namespace lotus
