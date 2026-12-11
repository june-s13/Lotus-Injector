#include "lotus/core/Logger.hpp"
#include "lotus/core/Process.hpp"
#include "lotus/core/StringUtils.hpp"

#include <filesystem>
#include <mutex>
#include <vector>

#include "methods/InjectorCommon.hpp"
#include "methods/Methods.hpp"

namespace lotus::methods {
namespace {

// Hooks installed this way keep the DLL mapped in the target only while the
// HHOOK lives. We retain them for the lifetime of the Lotus process (the OS
// tears them down on exit, unmapping the DLL from the target then).
std::mutex g_hookMutex;
std::vector<HHOOK> g_liveHooks;

struct GuiThreadSearch {
    DWORD pid;
    std::vector<DWORD> threadIds;
};

BOOL CALLBACK collectGuiThreads(HWND window, LPARAM param) {
    auto* search = reinterpret_cast<GuiThreadSearch*>(param);
    DWORD owner = 0;
    const DWORD tid = ::GetWindowThreadProcessId(window, &owner);
    if (owner == search->pid && tid != 0) {
        search->threadIds.push_back(tid);
    }
    return TRUE;
}

/// The DLL must export a WH_GETMESSAGE-compatible procedure. We try the Lotus
/// convention first, then a couple of common names.
HOOKPROC resolveHookProc(HMODULE module) {
    for (const char* name : {"LotusHookProc", "GetMsgProc", "HookProc"}) {
        if (auto proc = ::GetProcAddress(module, name)) {
            return reinterpret_cast<HOOKPROC>(proc);
        }
    }
    return nullptr;
}

class SetWindowsHookInjector final : public IInjector {
public:
    InjectionMethod method() const override { return InjectionMethod::SetWindowsHook; }

    InjectionResult inject(const InjectionRequest& request) override {
        // Validate arch/access even though SetWindowsHookEx does the mapping.
        std::string error;
        auto target = acquireTarget(request, PROCESS_QUERY_LIMITED_INFORMATION, error);
        if (!target) {
            return InjectionResult::fail(error);
        }

        // Load the DLL in *our* process to obtain its module handle and the
        // exported hook procedure that SetWindowsHookEx needs.
        const std::wstring widePath = absolutePath(request.dllPath);
        HMODULE localModule = ::LoadLibraryW(widePath.c_str());
        if (!localModule) {
            return InjectionResult::fail("LoadLibraryW on the DLL (in the injector) failed: " +
                                         str::formatSystemError(::GetLastError()) +
                                         " — check the DLL's architecture.");
        }

        HOOKPROC hookProc = resolveHookProc(localModule);
        if (!hookProc) {
            ::FreeLibrary(localModule);
            return InjectionResult::fail(
                "The DLL exports no hook procedure. Export one named 'LotusHookProc' "
                "(LRESULT CALLBACK proc(int, WPARAM, LPARAM)).");
        }

        GuiThreadSearch search{request.pid, {}};
        ::EnumWindows(collectGuiThreads, reinterpret_cast<LPARAM>(&search));
        if (search.threadIds.empty()) {
            ::FreeLibrary(localModule);
            return InjectionResult::fail(
                "Target has no GUI thread (top-level window). SetWindowsHookEx needs one; "
                "use another method for console/service processes.");
        }

        std::size_t installed = 0;
        for (const DWORD tid : search.threadIds) {
            HHOOK hook = ::SetWindowsHookExW(WH_GETMESSAGE, hookProc, localModule, tid);
            if (!hook) {
                continue;
            }
            // Nudge the thread so the hook fires and the DLL maps in.
            ::PostThreadMessageW(tid, WM_NULL, 0, 0);
            {
                std::lock_guard lock(g_hookMutex);
                g_liveHooks.push_back(hook);
            }
            ++installed;
        }

        if (installed == 0) {
            ::FreeLibrary(localModule);
            return InjectionResult::fail("SetWindowsHookExW failed on every GUI thread: " +
                                         str::formatSystemError(::GetLastError()));
        }

        const std::string moduleName = std::filesystem::path(widePath).filename().string();
        if (waitForModule(request.pid, moduleName, request.options.timeoutMs)) {
            return InjectionResult::ok(
                "DLL mapped via SetWindowsHookEx on " + std::to_string(installed) +
                " GUI thread(s). The hook stays active while Lotus is running.");
        }

        return InjectionResult::fail(
            "Hook installed but the DLL has not mapped yet — the target may not be pumping "
            "messages. It will map on its next GetMessage/PeekMessage.");
    }

private:
    static bool waitForModule(DWORD pid, const std::string& moduleName, DWORD timeoutMs) {
        const DWORD deadline = ::GetTickCount() + timeoutMs;
        do {
            if (process::isModuleLoaded(pid, moduleName)) {
                return true;
            }
            ::Sleep(100);
        } while (::GetTickCount() < deadline);
        return false;
    }
};

} // namespace

std::unique_ptr<IInjector> makeSetWindowsHook() {
    return std::make_unique<SetWindowsHookInjector>();
}

} // namespace lotus::methods
