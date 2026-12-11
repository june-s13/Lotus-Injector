#pragma once

#include "lotus/core/WinHandle.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <windows.h>

namespace lotus {

/// Processor architecture of an image or process.
enum class Architecture { Unknown, X86, X64 };

[[nodiscard]] std::string_view toString(Architecture arch);

/// A snapshot of one running process.
struct ProcessInfo {
    std::uint32_t pid = 0;
    std::string name;      ///< Image base name, e.g. "notepad.exe".
    std::string imagePath; ///< Full path when obtainable, else empty.
    Architecture arch = Architecture::Unknown;
    bool accessible = false; ///< Whether we could open it for query.
};

/// A module (DLL/EXE) mapped into a process.
struct ModuleInfo {
    std::string name;
    std::string path;
    std::uintptr_t baseAddress = 0;
    std::uint32_t size = 0;
};

/// Architecture of the injector process itself (compile target).
[[nodiscard]] Architecture currentProcessArchitecture();

/// Architecture of an already-opened process handle.
[[nodiscard]] Architecture processArchitecture(HANDLE process);

/// Open a process with the given access rights, returning an RAII handle.
/// On failure the returned handle is empty and GetLastError() is set.
[[nodiscard]] WinHandle openProcess(std::uint32_t pid, DWORD access);

/// Unload a module from a process by its base address (remote FreeLibrary).
/// The inverse of injection — useful after a LoadLibrary-based inject. Returns
/// false and fills `error` on failure.
[[nodiscard]] bool ejectModule(std::uint32_t pid, std::uintptr_t moduleBase, std::string& error);

namespace process {

/// Enumerate every process visible to the caller, sorted by PID.
[[nodiscard]] std::vector<ProcessInfo> enumerate();

/// Look up a single process by PID.
[[nodiscard]] std::optional<ProcessInfo> byPid(std::uint32_t pid);

/// Find processes by image name. When `exact` is false, a case-insensitive
/// substring match is used (handy for "chrome" -> "chrome.exe").
[[nodiscard]] std::vector<ProcessInfo> byName(std::string_view name, bool exact = true);

/// List the modules mapped into a process. Requires query access.
[[nodiscard]] std::vector<ModuleInfo> modules(std::uint32_t pid);

/// True if a module whose base name matches `moduleName` is already loaded.
[[nodiscard]] bool isModuleLoaded(std::uint32_t pid, std::string_view moduleName);

} // namespace process
} // namespace lotus
