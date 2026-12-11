#include "lotus/core/Logger.hpp"
#include "lotus/core/Process.hpp"
#include "lotus/core/StringUtils.hpp"

#include <cstring>
#include <filesystem>
#include <initializer_list>
#include <vector>

#include <tlhelp32.h>

#include "methods/InjectorCommon.hpp"
#include "methods/Methods.hpp"

namespace lotus::methods {
namespace {

/// Small helper for hand-assembling position-dependent shellcode.
class CodeBuilder {
public:
    void byte(std::uint8_t b) { bytes_.push_back(b); }
    void bytes(std::initializer_list<std::uint8_t> bs) { bytes_.insert(bytes_.end(), bs); }

    /// Append a little-endian pointer-sized immediate.
    void imm(std::uintptr_t value) {
        for (std::size_t i = 0; i < sizeof(std::uintptr_t); ++i) {
            bytes_.push_back(static_cast<std::uint8_t>((value >> (8 * i)) & 0xFF));
        }
    }

    [[nodiscard]] const std::vector<std::uint8_t>& data() const { return bytes_; }

private:
    std::vector<std::uint8_t> bytes_;
};

/// Build a stub that preserves the interrupted thread's state, calls
/// LoadLibraryW(path), then jumps back to where the thread was suspended.
std::vector<std::uint8_t>
buildStub(std::uintptr_t loadLibrary, std::uintptr_t pathAddr, std::uintptr_t returnAddr) {
    CodeBuilder code;
#ifdef _WIN64
    // Save volatiles + flags, realign the stack, call, restore, jmp [rip+0].
    code.bytes({0x50});                   // push rax
    code.bytes({0x51});                   // push rcx
    code.bytes({0x52});                   // push rdx
    code.bytes({0x41, 0x50});             // push r8
    code.bytes({0x41, 0x51});             // push r9
    code.bytes({0x41, 0x52});             // push r10
    code.bytes({0x41, 0x53});             // push r11
    code.bytes({0x55});                   // push rbp
    code.bytes({0x9C});                   // pushfq
    code.bytes({0x48, 0x89, 0xE5});       // mov rbp, rsp
    code.bytes({0x48, 0x83, 0xE4, 0xF0}); // and rsp, -16   (align)
    code.bytes({0x48, 0x83, 0xEC, 0x20}); // sub rsp, 0x20  (shadow space)
    code.bytes({0x48, 0xB9});             // mov rcx, imm64  (path)
    code.imm(pathAddr);
    code.bytes({0x48, 0xB8}); // mov rax, imm64  (LoadLibraryW)
    code.imm(loadLibrary);
    code.bytes({0xFF, 0xD0});                         // call rax
    code.bytes({0x48, 0x89, 0xEC});                   // mov rsp, rbp
    code.bytes({0x9D});                               // popfq
    code.bytes({0x5D});                               // pop rbp
    code.bytes({0x41, 0x5B});                         // pop r11
    code.bytes({0x41, 0x5A});                         // pop r10
    code.bytes({0x41, 0x59});                         // pop r9
    code.bytes({0x41, 0x58});                         // pop r8
    code.bytes({0x5A});                               // pop rdx
    code.bytes({0x59});                               // pop rcx
    code.bytes({0x58});                               // pop rax
    code.bytes({0xFF, 0x25, 0x00, 0x00, 0x00, 0x00}); // jmp qword ptr [rip+0]
    code.imm(returnAddr);                             // the absolute address to resume at
#else
    code.bytes({0x9C}); // pushfd
    code.bytes({0x60}); // pushad
    code.bytes({0x68}); // push imm32 (path)
    code.imm(pathAddr);
    code.bytes({0xB8}); // mov eax, imm32 (LoadLibraryW)
    code.imm(loadLibrary);
    code.bytes({0xFF, 0xD0}); // call eax   (stdcall cleans its arg)
    code.bytes({0x61});       // popad
    code.bytes({0x9D});       // popfd
    code.bytes({0x68});       // push imm32 (original eip)
    code.imm(returnAddr);
    code.bytes({0xC3}); // ret
#endif
    return {code.data().begin(), code.data().end()};
}

DWORD firstThreadOf(DWORD pid) {
    WinHandle snapshot{::CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0)};
    if (!snapshot) {
        return 0;
    }
    THREADENTRY32 entry{};
    entry.dwSize = sizeof(entry);
    if (::Thread32First(snapshot.get(), &entry)) {
        do {
            if (entry.th32OwnerProcessID == pid) {
                return entry.th32ThreadID;
            }
        } while (::Thread32Next(snapshot.get(), &entry));
    }
    return 0;
}

/// Suspend one thread, redirect it through a LoadLibrary stub, resume. The stub
/// restores every register and flag and jumps back, so the victim thread is
/// unaware it made a detour.
class ThreadHijackInjector final : public IInjector {
public:
    InjectionMethod method() const override { return InjectionMethod::ThreadHijack; }

    InjectionResult inject(const InjectionRequest& request) override {
        auto loadLibrary =
            reinterpret_cast<std::uintptr_t>(systemProcAddress(L"kernel32.dll", "LoadLibraryW"));
        if (!loadLibrary) {
            return InjectionResult::fail("Could not resolve kernel32!LoadLibraryW");
        }

        std::string error;
        auto target = acquireTarget(request, kStandardAccess, error);
        if (!target) {
            return InjectionResult::fail(error);
        }

        const DWORD tid = firstThreadOf(request.pid);
        if (tid == 0) {
            return InjectionResult::fail("No hijackable thread found in the target");
        }

        WinHandle thread{::OpenThread(
            THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_SET_CONTEXT, FALSE, tid)};
        if (!thread) {
            return InjectionResult::fail("OpenThread failed: " +
                                         str::formatSystemError(::GetLastError()));
        }

        // Write the DLL path into the target.
        const std::wstring widePath = absolutePath(request.dllPath);
        const SIZE_T pathBytes = (widePath.size() + 1) * sizeof(wchar_t);
        RemoteMemory pathMemory(target->get(), pathBytes);
        if (!pathMemory.valid() || !pathMemory.write(widePath.c_str(), pathBytes)) {
            return InjectionResult::fail("Writing the DLL path into the target failed");
        }

        if (::SuspendThread(thread.get()) == static_cast<DWORD>(-1)) {
            return InjectionResult::fail("SuspendThread failed: " +
                                         str::formatSystemError(::GetLastError()));
        }
        // Ensure we always resume, even on an early return.
        struct ResumeGuard {
            HANDLE t;
            ~ResumeGuard() { ::ResumeThread(t); }
        } resumeGuard{thread.get()};

        CONTEXT context{};
        context.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
        if (!::GetThreadContext(thread.get(), &context)) {
            return InjectionResult::fail("GetThreadContext failed: " +
                                         str::formatSystemError(::GetLastError()));
        }

#ifdef _WIN64
        const std::uintptr_t originalIp = context.Rip;
#else
        const std::uintptr_t originalIp = context.Eip;
#endif

        const auto stub = buildStub(loadLibrary, pathMemory.addressValue(), originalIp);
        RemoteMemory stubMemory(target->get(), stub.size(), PAGE_EXECUTE_READWRITE);
        if (!stubMemory.valid() || !stubMemory.write(stub.data(), stub.size())) {
            return InjectionResult::fail("Allocating/writing the hijack stub failed");
        }

#ifdef _WIN64
        context.Rip = stubMemory.addressValue();
#else
        context.Eip = static_cast<DWORD>(stubMemory.addressValue());
#endif
        if (!::SetThreadContext(thread.get(), &context)) {
            return InjectionResult::fail("SetThreadContext failed: " +
                                         str::formatSystemError(::GetLastError()));
        }

        // The stub and path must outlive the hijacked thread's detour.
        pathMemory.detach();
        stubMemory.detach();

        // ResumeGuard resumes here; then confirm the module appeared.
        const std::string moduleName = std::filesystem::path(widePath).filename().string();
        const DWORD deadline = ::GetTickCount() + request.options.timeoutMs;
        do {
            ::Sleep(75);
            if (process::isModuleLoaded(request.pid, moduleName)) {
                return InjectionResult::ok("DLL loaded via thread hijacking (thread " +
                                           std::to_string(tid) + ")");
            }
        } while (::GetTickCount() < deadline);

        return InjectionResult::fail(
            "Hijack stub installed but the module has not appeared — the chosen thread may be "
            "blocked. Retrying often picks a livelier thread.");
    }
};

} // namespace

std::unique_ptr<IInjector> makeThreadHijack() {
    return std::make_unique<ThreadHijackInjector>();
}

} // namespace lotus::methods
