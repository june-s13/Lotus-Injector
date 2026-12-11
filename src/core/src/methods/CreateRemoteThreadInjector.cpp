#include "lotus/core/Logger.hpp"
#include "lotus/core/StringUtils.hpp"

#include "methods/InjectorCommon.hpp"
#include "methods/Methods.hpp"

namespace lotus::methods {
namespace {

/// The canonical technique, and a direct descendant of Lotus 1.x's only method.
///
/// 1. Allocate a buffer in the target and write the DLL's absolute path there.
/// 2. Start a remote thread whose entry point is kernel32!LoadLibraryW, passing
///    the path buffer as its argument.
/// 3. LoadLibraryW runs the DLL's loader (DllMain) and returns its HMODULE,
///    which the thread's exit code surfaces (low 32 bits on x64).
///
/// Loud and simple: the new thread and the LoadLibrary call are exactly what
/// most EDRs look for. It's the baseline every other method is measured against.
class CreateRemoteThreadInjector final : public IInjector {
public:
    InjectionMethod method() const override { return InjectionMethod::CreateRemoteThread; }

    InjectionResult inject(const InjectionRequest& request) override {
        const std::wstring widePath = absolutePath(request.dllPath);
        const SIZE_T pathBytes = (widePath.size() + 1) * sizeof(wchar_t);

        std::string error;
        auto target = acquireTarget(request, kStandardAccess, error);
        if (!target) {
            return InjectionResult::fail(error);
        }

        auto loadLibrary = reinterpret_cast<LPTHREAD_START_ROUTINE>(
            systemProcAddress(L"kernel32.dll", "LoadLibraryW"));
        if (!loadLibrary) {
            return InjectionResult::fail("Could not resolve kernel32!LoadLibraryW");
        }

        RemoteMemory pathMemory(target->get(), pathBytes);
        if (!pathMemory.valid()) {
            return InjectionResult::fail("VirtualAllocEx for DLL path failed: " +
                                         str::formatSystemError(::GetLastError()));
        }
        if (!pathMemory.write(widePath.c_str(), pathBytes)) {
            return InjectionResult::fail("WriteProcessMemory for DLL path failed: " +
                                         str::formatSystemError(::GetLastError()));
        }

        const auto outcome = runRemoteThread(
            target->get(), loadLibrary, pathMemory.address(), request.options.timeoutMs);
        if (!outcome.completed) {
            return InjectionResult::fail(outcome.error);
        }
        if (outcome.exitCode == 0) {
            return InjectionResult::fail(
                "LoadLibraryW returned NULL in the target — the DLL failed to load (check its "
                "architecture and dependencies).");
        }

        return InjectionResult::ok("DLL loaded via CreateRemoteThread", outcome.exitCode);
    }
};

} // namespace

std::unique_ptr<IInjector> makeCreateRemoteThread() {
    return std::make_unique<CreateRemoteThreadInjector>();
}

} // namespace lotus::methods
