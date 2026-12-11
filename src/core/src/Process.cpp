#include "lotus/core/Process.hpp"

#include "lotus/core/StringUtils.hpp"

#include <algorithm>

#include <psapi.h>
#include <tlhelp32.h>
#include <windows.h>

namespace lotus {
namespace {

/// Resolve IsWow64Process2 at runtime (available since Windows 10 1511).
/// It reports both the emulated and native machine, which is the only reliable
/// way to distinguish x86/x64/ARM64 without guessing.
using IsWow64Process2Fn = BOOL(WINAPI*)(HANDLE, USHORT*, USHORT*);

IsWow64Process2Fn resolveIsWow64Process2() {
    static IsWow64Process2Fn fn = [] {
        if (HMODULE k32 = ::GetModuleHandleW(L"kernel32.dll")) {
            return reinterpret_cast<IsWow64Process2Fn>(::GetProcAddress(k32, "IsWow64Process2"));
        }
        return static_cast<IsWow64Process2Fn>(nullptr);
    }();
    return fn;
}

Architecture machineToArch(USHORT machine) {
    switch (machine) {
        case IMAGE_FILE_MACHINE_I386:
            return Architecture::X86;
        case IMAGE_FILE_MACHINE_AMD64:
            return Architecture::X64;
        default:
            return Architecture::Unknown;
    }
}

bool hostIs64Bit() {
    SYSTEM_INFO si{};
    ::GetNativeSystemInfo(&si);
    return si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64 ||
           si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64;
}

} // namespace

std::string_view toString(Architecture arch) {
    switch (arch) {
        case Architecture::X86:
            return "x86";
        case Architecture::X64:
            return "x64";
        default:
            return "unknown";
    }
}

Architecture currentProcessArchitecture() {
    return processArchitecture(::GetCurrentProcess());
}

Architecture processArchitecture(HANDLE process) {
    if (auto fn = resolveIsWow64Process2()) {
        USHORT processMachine = IMAGE_FILE_MACHINE_UNKNOWN;
        USHORT nativeMachine = IMAGE_FILE_MACHINE_UNKNOWN;
        if (fn(process, &processMachine, &nativeMachine)) {
            // processMachine == UNKNOWN means "not emulated" -> runs natively.
            if (processMachine == IMAGE_FILE_MACHINE_UNKNOWN) {
                return machineToArch(nativeMachine);
            }
            return machineToArch(processMachine);
        }
    }

    // Fallback for pre-1511 systems.
    if (!hostIs64Bit()) {
        return Architecture::X86;
    }
    BOOL isWow64 = FALSE;
    if (::IsWow64Process(process, &isWow64)) {
        return isWow64 ? Architecture::X86 : Architecture::X64;
    }
    return Architecture::Unknown;
}

WinHandle openProcess(std::uint32_t pid, DWORD access) {
    return WinHandle{::OpenProcess(access, FALSE, pid)};
}

bool ejectModule(std::uint32_t pid, std::uintptr_t moduleBase, std::string& error) {
    WinHandle process = openProcess(pid,
                                    PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION |
                                        PROCESS_VM_OPERATION | PROCESS_VM_READ);
    if (!process) {
        error = "OpenProcess failed: " + str::formatSystemError(::GetLastError());
        return false;
    }

    HMODULE kernel32 = ::GetModuleHandleW(L"kernel32.dll");
    auto freeLibrary =
        kernel32
            ? reinterpret_cast<LPTHREAD_START_ROUTINE>(::GetProcAddress(kernel32, "FreeLibrary"))
            : nullptr;
    if (!freeLibrary) {
        error = "Could not resolve kernel32!FreeLibrary";
        return false;
    }

    WinHandle thread{::CreateRemoteThread(
        process.get(), nullptr, 0, freeLibrary, reinterpret_cast<LPVOID>(moduleBase), 0, nullptr)};
    if (!thread) {
        error = "CreateRemoteThread failed: " + str::formatSystemError(::GetLastError());
        return false;
    }

    ::WaitForSingleObject(thread.get(), 10000);
    DWORD exitCode = 0;
    ::GetExitCodeThread(thread.get(), &exitCode);
    if (exitCode == 0) {
        error = "FreeLibrary returned FALSE in the target (wrong module base?)";
        return false;
    }
    return true;
}

namespace process {
namespace {

std::string queryImagePath(HANDLE process) {
    wchar_t path[MAX_PATH];
    DWORD size = MAX_PATH;
    if (::QueryFullProcessImageNameW(process, 0, path, &size)) {
        return str::narrow({path, size});
    }
    return {};
}

ProcessInfo describe(std::uint32_t pid, std::wstring_view imageName) {
    ProcessInfo info;
    info.pid = pid;
    info.name = str::narrow(imageName);

    WinHandle handle = openProcess(pid, PROCESS_QUERY_LIMITED_INFORMATION);
    if (handle) {
        info.accessible = true;
        info.arch = processArchitecture(handle.get());
        info.imagePath = queryImagePath(handle.get());
    }
    return info;
}

} // namespace

std::vector<ProcessInfo> enumerate() {
    std::vector<ProcessInfo> result;

    WinHandle snapshot{::CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)};
    if (!snapshot) {
        return result;
    }

    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (::Process32FirstW(snapshot.get(), &entry)) {
        do {
            if (entry.th32ProcessID == 0) {
                continue; // System Idle Process — never a target.
            }
            result.push_back(describe(entry.th32ProcessID, entry.szExeFile));
        } while (::Process32NextW(snapshot.get(), &entry));
    }

    std::sort(result.begin(), result.end(), [](const ProcessInfo& a, const ProcessInfo& b) {
        return a.pid < b.pid;
    });
    return result;
}

std::optional<ProcessInfo> byPid(std::uint32_t pid) {
    for (auto& p : enumerate()) {
        if (p.pid == pid) {
            return p;
        }
    }
    return std::nullopt;
}

std::vector<ProcessInfo> byName(std::string_view name, bool exact) {
    std::vector<ProcessInfo> matches;
    for (auto& p : enumerate()) {
        const bool hit = exact ? str::iequals(p.name, name) : str::icontains(p.name, name);
        if (hit) {
            matches.push_back(std::move(p));
        }
    }
    return matches;
}

std::vector<ModuleInfo> modules(std::uint32_t pid) {
    std::vector<ModuleInfo> result;

    // SNAPMODULE32 makes WOW64 (32-bit) modules visible from a 64-bit caller.
    WinHandle snapshot{::CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid)};
    if (!snapshot) {
        return result;
    }

    MODULEENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (::Module32FirstW(snapshot.get(), &entry)) {
        do {
            ModuleInfo m;
            m.name = str::narrow(entry.szModule);
            m.path = str::narrow(entry.szExePath);
            m.baseAddress = reinterpret_cast<std::uintptr_t>(entry.modBaseAddr);
            m.size = entry.modBaseSize;
            result.push_back(std::move(m));
        } while (::Module32NextW(snapshot.get(), &entry));
    }
    return result;
}

bool isModuleLoaded(std::uint32_t pid, std::string_view moduleName) {
    for (const auto& m : modules(pid)) {
        if (str::iequals(m.name, moduleName)) {
            return true;
        }
    }
    return false;
}

} // namespace process
} // namespace lotus
