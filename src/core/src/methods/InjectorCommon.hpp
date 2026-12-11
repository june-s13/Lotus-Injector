#pragma once

#include "lotus/core/Injector.hpp"
#include "lotus/core/Process.hpp"
#include "lotus/core/WinHandle.hpp"

#include <cstdint>
#include <string>
#include <vector>

#include <windows.h>

namespace lotus::methods {

/// Access rights sufficient for the thread-based LoadLibrary techniques.
inline constexpr DWORD kStandardAccess = PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION |
                                         PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ;

/// An opened, architecture-validated target.
struct TargetProcess {
    WinHandle handle;
    ProcessInfo info;
    [[nodiscard]] HANDLE get() const noexcept { return handle.get(); }
};

/// Open `request.pid` with `access` and confirm it matches the injector's
/// architecture. On failure returns std::nullopt and fills `error`.
[[nodiscard]] std::optional<TargetProcess>
acquireTarget(const InjectionRequest& request, DWORD access, std::string& error);

/// RAII guard around VirtualAllocEx / VirtualFreeEx in a remote process.
class RemoteMemory {
public:
    RemoteMemory() = default;
    RemoteMemory(HANDLE process,
                 SIZE_T size,
                 DWORD protect = PAGE_READWRITE,
                 DWORD allocationType = MEM_COMMIT | MEM_RESERVE,
                 LPVOID desiredBase = nullptr);

    RemoteMemory(const RemoteMemory&) = delete;
    RemoteMemory& operator=(const RemoteMemory&) = delete;
    RemoteMemory(RemoteMemory&& other) noexcept;
    RemoteMemory& operator=(RemoteMemory&& other) noexcept;
    ~RemoteMemory();

    [[nodiscard]] bool valid() const noexcept { return address_ != nullptr; }
    [[nodiscard]] LPVOID address() const noexcept { return address_; }
    [[nodiscard]] std::uintptr_t addressValue() const noexcept {
        return reinterpret_cast<std::uintptr_t>(address_);
    }
    [[nodiscard]] SIZE_T size() const noexcept { return size_; }

    /// Copy `bytes` into the allocation at `offset`.
    [[nodiscard]] bool write(const void* data, SIZE_T bytes, SIZE_T offset = 0) const;

    /// Change protection on the whole allocation (or a sub-range).
    [[nodiscard]] bool
    protect(DWORD newProtect, DWORD* previous = nullptr, SIZE_T bytes = 0, SIZE_T offset = 0) const;

    /// Relinquish ownership so the memory is *not* freed on destruction — used
    /// when the mapped image must persist in the target.
    LPVOID detach() noexcept;

private:
    void dispose() noexcept;

    HANDLE process_ = nullptr;
    LPVOID address_ = nullptr;
    SIZE_T size_ = 0;
};

/// Result of waiting on a remote thread.
struct RemoteThreadOutcome {
    bool completed = false; ///< Thread finished before the timeout.
    DWORD exitCode = 0;     ///< GetExitCodeThread value (truncated on x64).
    std::string error;      ///< Non-empty on failure.
};

/// Create a remote thread at `start(param)` and wait up to `timeoutMs`.
[[nodiscard]] RemoteThreadOutcome
runRemoteThread(HANDLE process, LPTHREAD_START_ROUTINE start, LPVOID param, DWORD timeoutMs);

/// Address of a function in a system DLL (kernel32/ntdll). For well-known
/// system DLLs this base is shared across same-architecture processes, so the
/// returned pointer is also valid inside the target. Returns nullptr on miss.
[[nodiscard]] FARPROC systemProcAddress(const wchar_t* module, const char* function);

/// Read an entire file into memory.
[[nodiscard]] std::vector<std::uint8_t> readFile(const std::string& path, std::string& error);

/// Resolve a possibly-relative UTF-8 path to an absolute wide path.
[[nodiscard]] std::wstring absolutePath(const std::string& path);

} // namespace lotus::methods
