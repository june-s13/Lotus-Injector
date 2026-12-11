// ---------------------------------------------------------------------------
// Lotus demo payload — a deliberately benign DLL used to verify that injection
// worked. On load it pops a message box (from a worker thread, to stay off the
// loader lock). It also exports the hook procedure the SetWindowsHookEx method
// needs, and a ReflectiveLoader for the reflective method.
//
// There is nothing malicious here by design: it is the "hello world" target for
// exercising the injector during authorized testing.
// ---------------------------------------------------------------------------
#include <windows.h>

namespace {

DWORD WINAPI announce(LPVOID module) {
    wchar_t text[256];
    wsprintfW(text,
              L"Lotus demo payload loaded successfully.\n\n"
              L"Host PID: %lu\n"
              L"Module base: 0x%p\n\n"
              L"Injection confirmed. This DLL is benign.",
              GetCurrentProcessId(),
              module);
    MessageBoxW(nullptr, text, L"Lotus \x2022 Injected", MB_OK | MB_ICONINFORMATION | MB_TOPMOST);
    return 0;
}

} // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID /*reserved*/) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        if (HANDLE thread = CreateThread(nullptr, 0, announce, module, 0, nullptr)) {
            CloseHandle(thread);
        }
    }
    return TRUE;
}

// WH_GETMESSAGE-compatible procedure for the SetWindowsHookEx injection method.
// Exported (undecorated) via demo_dll.def.
extern "C" LRESULT CALLBACK LotusHookProc(int code, WPARAM wParam, LPARAM lParam) {
    return CallNextHookEx(nullptr, code, wParam, lParam);
}
