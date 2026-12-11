#include "methods/InjectorCommon.hpp"

#include "lotus/core/Logger.hpp"
#include "lotus/core/StringUtils.hpp"

#include <filesystem>
#include <fstream>
#include <utility>

namespace lotus::methods {

std::optional<TargetProcess>
acquireTarget(const InjectionRequest& request, DWORD access, std::string& error) {
    TargetProcess target;
    target.handle = openProcess(request.pid, access);
    if (!target.handle) {
        error = "OpenProcess(pid=" + std::to_string(request.pid) +
                ") failed: " + str::formatSystemError(::GetLastError());
        return std::nullopt;
    }

    target.info.pid = request.pid;
    target.info.arch = processArchitecture(target.handle.get());

    const Architecture self = currentProcessArchitecture();
    if (target.info.arch != Architecture::Unknown && target.info.arch != self) {
        error = "Architecture mismatch: injector is " + std::string(toString(self)) +
                " but target is " + std::string(toString(target.info.arch)) +
                ". Build and run the matching (x86/x64) Lotus binary.";
        return std::nullopt;
    }

    return target;
}

// ---------------------------------------------------------------------------
// RemoteMemory
// ---------------------------------------------------------------------------
RemoteMemory::RemoteMemory(
    HANDLE process, SIZE_T size, DWORD protect, DWORD allocationType, LPVOID desiredBase)
    : process_(process), size_(size) {
    address_ = ::VirtualAllocEx(process_, desiredBase, size, allocationType, protect);
}

RemoteMemory::RemoteMemory(RemoteMemory&& other) noexcept
    : process_(other.process_), address_(other.address_), size_(other.size_) {
    other.address_ = nullptr;
    other.size_ = 0;
}

RemoteMemory& RemoteMemory::operator=(RemoteMemory&& other) noexcept {
    if (this != &other) {
        dispose();
        process_ = other.process_;
        address_ = other.address_;
        size_ = other.size_;
        other.address_ = nullptr;
        other.size_ = 0;
    }
    return *this;
}

RemoteMemory::~RemoteMemory() {
    dispose();
}

void RemoteMemory::dispose() noexcept {
    if (address_ && process_) {
        ::VirtualFreeEx(process_, address_, 0, MEM_RELEASE);
    }
    address_ = nullptr;
    size_ = 0;
}

bool RemoteMemory::write(const void* data, SIZE_T bytes, SIZE_T offset) const {
    if (!valid() || offset + bytes > size_) {
        return false;
    }
    SIZE_T written = 0;
    auto* dst = static_cast<std::uint8_t*>(address_) + offset;
    return ::WriteProcessMemory(process_, dst, data, bytes, &written) && written == bytes;
}

bool RemoteMemory::protect(DWORD newProtect, DWORD* previous, SIZE_T bytes, SIZE_T offset) const {
    if (!valid()) {
        return false;
    }
    DWORD old = 0;
    auto* dst = static_cast<std::uint8_t*>(address_) + offset;
    const SIZE_T span = bytes ? bytes : size_ - offset;
    const bool ok = ::VirtualProtectEx(process_, dst, span, newProtect, &old) != 0;
    if (previous) {
        *previous = old;
    }
    return ok;
}

LPVOID RemoteMemory::detach() noexcept {
    return std::exchange(address_, nullptr);
}

// ---------------------------------------------------------------------------
// Remote thread execution
// ---------------------------------------------------------------------------
RemoteThreadOutcome
runRemoteThread(HANDLE process, LPTHREAD_START_ROUTINE start, LPVOID param, DWORD timeoutMs) {
    RemoteThreadOutcome outcome;

    WinHandle thread{::CreateRemoteThread(process, nullptr, 0, start, param, 0, nullptr)};
    if (!thread) {
        outcome.error = "CreateRemoteThread failed: " + str::formatSystemError(::GetLastError());
        return outcome;
    }

    const DWORD waited = ::WaitForSingleObject(thread.get(), timeoutMs);
    if (waited == WAIT_TIMEOUT) {
        outcome.error = "Remote thread did not finish within " + std::to_string(timeoutMs) + " ms";
        return outcome;
    }
    if (waited != WAIT_OBJECT_0) {
        outcome.error = "WaitForSingleObject failed: " + str::formatSystemError(::GetLastError());
        return outcome;
    }

    ::GetExitCodeThread(thread.get(), &outcome.exitCode);
    outcome.completed = true;
    return outcome;
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
FARPROC systemProcAddress(const wchar_t* module, const char* function) {
    HMODULE handle = ::GetModuleHandleW(module);
    if (!handle) {
        handle = ::LoadLibraryW(module); // ntdll/kernel32 are already present; harmless.
    }
    return handle ? ::GetProcAddress(handle, function) : nullptr;
}

std::vector<std::uint8_t> readFile(const std::string& path, std::string& error) {
    std::ifstream file(std::filesystem::path(str::widen(path)), std::ios::binary);
    if (!file) {
        error = "Cannot open file: " + path;
        return {};
    }
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(file)),
                                    std::istreambuf_iterator<char>());
    if (bytes.empty()) {
        error = "File is empty: " + path;
    }
    return bytes;
}

std::wstring absolutePath(const std::string& path) {
    std::error_code ec;
    auto absolute = std::filesystem::absolute(std::filesystem::path(str::widen(path)), ec);
    return ec ? str::widen(path) : absolute.wstring();
}

} // namespace lotus::methods
