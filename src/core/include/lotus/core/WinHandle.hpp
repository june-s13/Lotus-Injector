#pragma once

#include <utility>

#include <windows.h>

namespace lotus {

/// RAII wrapper for a Win32 HANDLE.
///
/// Win32 uses two different "null" sentinels: most APIs return `nullptr`, but a
/// few (CreateFile, ...) return INVALID_HANDLE_VALUE. We treat both as empty so
/// the wrapper is safe to assign from either family of call.
class WinHandle {
public:
    WinHandle() noexcept = default;
    explicit WinHandle(HANDLE handle) noexcept : handle_(handle) {}

    WinHandle(const WinHandle&) = delete;
    WinHandle& operator=(const WinHandle&) = delete;

    WinHandle(WinHandle&& other) noexcept : handle_(other.release()) {}
    WinHandle& operator=(WinHandle&& other) noexcept {
        if (this != &other) {
            reset(other.release());
        }
        return *this;
    }

    ~WinHandle() { reset(); }

    [[nodiscard]] HANDLE get() const noexcept { return handle_; }
    [[nodiscard]] bool valid() const noexcept {
        return handle_ != nullptr && handle_ != INVALID_HANDLE_VALUE;
    }
    explicit operator bool() const noexcept { return valid(); }

    /// Relinquish ownership without closing.
    [[nodiscard]] HANDLE release() noexcept { return std::exchange(handle_, nullptr); }

    /// Close the current handle and optionally adopt a new one.
    void reset(HANDLE handle = nullptr) noexcept {
        if (valid()) {
            ::CloseHandle(handle_);
        }
        handle_ = handle;
    }

private:
    HANDLE handle_ = nullptr;
};

} // namespace lotus
