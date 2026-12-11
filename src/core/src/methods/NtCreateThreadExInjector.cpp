#include "lotus/core/Logger.hpp"
#include "lotus/core/StringUtils.hpp"

#include <cstdio>
#include <string>

#include <winternl.h>

#include "methods/InjectorCommon.hpp"
#include "methods/Methods.hpp"

namespace lotus::methods {
namespace {

// Undocumented but stable ntdll routine that CreateRemoteThread ultimately
// calls. Going straight to it skips the kernel32-layer instrumentation that
// some products hook, which is why it's a staple of injection toolkits.
using NtCreateThreadExFn = NTSTATUS(NTAPI*)(PHANDLE threadHandle,
                                            ACCESS_MASK desiredAccess,
                                            PVOID objectAttributes,
                                            HANDLE processHandle,
                                            PVOID startRoutine,
                                            PVOID argument,
                                            ULONG createFlags,
                                            SIZE_T zeroBits,
                                            SIZE_T stackSize,
                                            SIZE_T maximumStackSize,
                                            PVOID attributeList);

class NtCreateThreadExInjector final : public IInjector {
public:
    InjectionMethod method() const override { return InjectionMethod::NtCreateThreadEx; }

    InjectionResult inject(const InjectionRequest& request) override {
        auto ntCreateThreadEx = reinterpret_cast<NtCreateThreadExFn>(
            systemProcAddress(L"ntdll.dll", "NtCreateThreadEx"));
        if (!ntCreateThreadEx) {
            return InjectionResult::fail("Could not resolve ntdll!NtCreateThreadEx");
        }
        auto loadLibrary = systemProcAddress(L"kernel32.dll", "LoadLibraryW");
        if (!loadLibrary) {
            return InjectionResult::fail("Could not resolve kernel32!LoadLibraryW");
        }

        std::string error;
        auto target = acquireTarget(request, kStandardAccess, error);
        if (!target) {
            return InjectionResult::fail(error);
        }

        const std::wstring widePath = absolutePath(request.dllPath);
        const SIZE_T pathBytes = (widePath.size() + 1) * sizeof(wchar_t);

        RemoteMemory pathMemory(target->get(), pathBytes);
        if (!pathMemory.valid() || !pathMemory.write(widePath.c_str(), pathBytes)) {
            return InjectionResult::fail("Writing the DLL path into the target failed: " +
                                         str::formatSystemError(::GetLastError()));
        }

        HANDLE rawThread = nullptr;
        const NTSTATUS status = ntCreateThreadEx(&rawThread,
                                                 THREAD_ALL_ACCESS,
                                                 nullptr,
                                                 target->get(),
                                                 loadLibrary,
                                                 pathMemory.address(),
                                                 /*createFlags=*/0,
                                                 0,
                                                 0,
                                                 0,
                                                 nullptr);
        if (status < 0 || !rawThread) {
            return InjectionResult::fail("NtCreateThreadEx failed with NTSTATUS 0x" +
                                         toHex(static_cast<std::uint32_t>(status)));
        }

        WinHandle thread{rawThread};
        if (::WaitForSingleObject(thread.get(), request.options.timeoutMs) == WAIT_TIMEOUT) {
            return InjectionResult::fail("Remote thread did not finish before the timeout");
        }

        DWORD exitCode = 0;
        ::GetExitCodeThread(thread.get(), &exitCode);
        if (exitCode == 0) {
            return InjectionResult::fail("LoadLibraryW returned NULL in the target");
        }

        return InjectionResult::ok("DLL loaded via NtCreateThreadEx", exitCode);
    }

private:
    static std::string toHex(std::uint32_t value) {
        char buffer[16];
        std::snprintf(buffer, sizeof(buffer), "%08X", value);
        return buffer;
    }
};

} // namespace

std::unique_ptr<IInjector> makeNtCreateThreadEx() {
    return std::make_unique<NtCreateThreadExInjector>();
}

} // namespace lotus::methods
