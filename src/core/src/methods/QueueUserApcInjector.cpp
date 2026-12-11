#include "lotus/core/Logger.hpp"
#include "lotus/core/Process.hpp"
#include "lotus/core/StringUtils.hpp"

#include <filesystem>
#include <vector>

#include <tlhelp32.h>

#include "methods/InjectorCommon.hpp"
#include "methods/Methods.hpp"

namespace lotus::methods {
namespace {

std::vector<DWORD> threadsOf(DWORD pid) {
    std::vector<DWORD> threads;
    WinHandle snapshot{::CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0)};
    if (!snapshot) {
        return threads;
    }
    THREADENTRY32 entry{};
    entry.dwSize = sizeof(entry);
    if (::Thread32First(snapshot.get(), &entry)) {
        do {
            if (entry.th32OwnerProcessID == pid) {
                threads.push_back(entry.th32ThreadID);
            }
        } while (::Thread32Next(snapshot.get(), &entry));
    }
    return threads;
}

/// Queue an APC calling LoadLibraryW onto *every* thread of the target. The
/// APC fires the moment any one of them enters an alertable wait (SleepEx,
/// WaitForSingleObjectEx, GetMessage, ...), so this is quiet but opportunistic:
/// a process with only busy, non-alertable threads may never run it.
class QueueUserApcInjector final : public IInjector {
public:
    InjectionMethod method() const override { return InjectionMethod::QueueUserApc; }

    InjectionResult inject(const InjectionRequest& request) override {
        auto loadLibrary =
            reinterpret_cast<PAPCFUNC>(systemProcAddress(L"kernel32.dll", "LoadLibraryW"));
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
            return InjectionResult::fail("Writing the DLL path into the target failed");
        }

        const auto threads = threadsOf(request.pid);
        if (threads.empty()) {
            return InjectionResult::fail("Target has no enumerable threads to queue an APC on");
        }

        std::size_t queued = 0;
        for (const DWORD tid : threads) {
            WinHandle thread{::OpenThread(THREAD_SET_CONTEXT, FALSE, tid)};
            if (thread && ::QueueUserAPC(loadLibrary, thread.get(), pathMemory.addressValue())) {
                ++queued;
            }
        }
        if (queued == 0) {
            return InjectionResult::fail("Failed to queue an APC on any target thread");
        }
        LOTUS_DEBUG("Queued LoadLibrary APC on {} of {} threads", queued, threads.size());

        // The allocation must outlive the APC, so keep it mapped and poll the
        // module list to confirm the APC actually fired.
        pathMemory.detach();

        const std::string moduleName =
            std::filesystem::path(str::widen(request.dllPath)).filename().string();
        if (waitForModule(request.pid, moduleName, request.options.timeoutMs)) {
            return InjectionResult::ok("DLL loaded via QueueUserAPC on " + std::to_string(queued) +
                                       " thread(s)");
        }

        return InjectionResult::fail(
            "APCs were queued on " + std::to_string(queued) +
            " thread(s) but none became alertable before the timeout — the DLL is not loaded "
            "yet. Try a target that idles in an alertable wait, or another method.");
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

std::unique_ptr<IInjector> makeQueueUserApc() {
    return std::make_unique<QueueUserApcInjector>();
}

} // namespace lotus::methods
