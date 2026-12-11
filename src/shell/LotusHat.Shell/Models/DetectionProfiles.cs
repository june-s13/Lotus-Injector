namespace LotusHat.Shell.Models;

/// <summary>
/// What a given injection method does on the wire, and what a defender sees.
/// This is a documented profile (authored from the engine's actual code), not a
/// live API trace — it's the teaching core of the Detection Lab.
/// </summary>
public sealed record DetectionProfile(
    string MethodId,
    IReadOnlyList<string> CallSequence,
    IReadOnlyList<string> Observables,
    string Notes);

public static class DetectionProfiles
{
    private static readonly Dictionary<string, DetectionProfile> Map = new()
    {
        ["create-remote-thread"] = new DetectionProfile("create-remote-thread",
            new[]
            {
                "OpenProcess(PROCESS_CREATE_THREAD | VM_OPERATION | VM_WRITE | VM_READ)",
                "VirtualAllocEx  — RW buffer for the DLL path",
                "WriteProcessMemory  — copy the path in",
                "GetProcAddress(kernel32!LoadLibraryW)",
                "CreateRemoteThread  — start address = LoadLibraryW",
                "WaitForSingleObject",
            },
            new[]
            {
                "Sysmon EID 8 (CreateRemoteThread) with start module kernel32",
                "Sysmon EID 7 (Image Loaded) for the injected DLL",
                "ETW-TI: cross-process VirtualAllocEx + WriteProcessMemory",
                "Kernel PsSetCreateThreadNotifyRoutine callback (remote thread)",
            },
            "The loudest technique. New remote thread whose entry is LoadLibraryW plus a " +
            "cross-process write is the textbook pattern every EDR watches."),

        ["nt-create-thread-ex"] = new DetectionProfile("nt-create-thread-ex",
            new[]
            {
                "OpenProcess(...)",
                "VirtualAllocEx / WriteProcessMemory  — DLL path",
                "GetProcAddress(ntdll!NtCreateThreadEx)",
                "NtCreateThreadEx  — start address = LoadLibraryW",
                "WaitForSingleObject",
            },
            new[]
            {
                "Still a remote thread → thread-creation kernel callback fires",
                "Sysmon EID 7 (Image Loaded) for the DLL",
                "ETW-TI cross-process alloc/write unchanged",
                "May bypass user-mode hooks placed on kernel32!CreateRemoteThread",
            },
            "Same effect as CreateRemoteThread, one layer lower. Useful for comparing sensors " +
            "that hook kernel32 against those watching the NT layer / kernel callbacks."),

        ["queue-user-apc"] = new DetectionProfile("queue-user-apc",
            new[]
            {
                "OpenProcess(...)",
                "VirtualAllocEx / WriteProcessMemory  — DLL path",
                "OpenThread(THREAD_SET_CONTEXT) for each target thread",
                "QueueUserAPC(LoadLibraryW)  — fires on next alertable wait",
            },
            new[]
            {
                "ETW-TI: NtQueueApcThread",
                "No new thread → no CreateRemoteThread (EID 8) signal",
                "Sysmon EID 7 (Image Loaded) once the APC runs",
                "Cross-process alloc/write still visible",
            },
            "Quieter — rides an existing thread. Opportunistic: fires only when a target thread " +
            "enters an alertable wait, so delivery timing is not guaranteed."),

        ["set-windows-hook"] = new DetectionProfile("set-windows-hook",
            new[]
            {
                "LoadLibraryW(dll)  — in the injector, to get the hook proc",
                "GetProcAddress(hook procedure)",
                "EnumWindows + GetWindowThreadProcessId  — find a GUI thread",
                "SetWindowsHookExW(WH_GETMESSAGE)",
                "PostThreadMessage  — nudge the hook to fire",
            },
            new[]
            {
                "The OS maps the DLL into hooked GUI processes (Image Loaded events)",
                "No VirtualAllocEx / WriteProcessMemory / CreateRemoteThread at all",
                "SetWindowsHookEx is itself a monitored, somewhat rare API",
                "DLL must exist on disk (file-backed image, not private memory)",
            },
            "No cross-process memory writes — the OS does the mapping. GUI processes only, and " +
            "the DLL stays mapped only while the hook is installed."),

        ["thread-hijack"] = new DetectionProfile("thread-hijack",
            new[]
            {
                "OpenProcess(...) + OpenThread(SUSPEND|GET/SET_CONTEXT)",
                "SuspendThread → GetThreadContext",
                "VirtualAllocEx  — DLL path + RWX stub",
                "WriteProcessMemory  — the LoadLibrary stub",
                "SetThreadContext (redirect RIP/EIP) → ResumeThread",
            },
            new[]
            {
                "ETW-TI: SetThreadContext on another process's thread",
                "RWX private allocation (the stub)",
                "No new thread created",
                "Sysmon EID 7 (Image Loaded) for the DLL",
            },
            "No new thread, but manipulating another thread's context is a strong heuristic on " +
            "its own and the executable stub lives in RWX private memory."),

        ["manual-map"] = new DetectionProfile("manual-map",
            new[]
            {
                "OpenProcess(...)",
                "VirtualAllocEx(SizeOfImage, RWX)  — the image",
                "WriteProcessMemory  — headers + sections",
                "VirtualAllocEx + WriteProcessMemory  — the loader stub",
                "CreateRemoteThread(stub)  — relocs, imports, TLS, DllMain in-target",
            },
            new[]
            {
                "RWX private allocation sized like a PE, with MZ/PE bytes and no file backing",
                "No LoadLibrary → NO Image Loaded (EID 7) event, no PEB module entry",
                "Remote thread whose start address is private (not a known module)",
                "Memory-scanning EDRs flag unbacked executable pages",
            },
            "The point of manual mapping: no loader bookkeeping. The trade-off is conspicuous " +
            "unbacked executable memory containing a PE."),

        ["reflective"] = new DetectionProfile("reflective",
            new[]
            {
                "OpenProcess(...)",
                "VirtualAllocEx(RWX)  — the raw DLL file",
                "WriteProcessMemory  — raw bytes",
                "CreateRemoteThread(ReflectiveLoader file offset)",
                "In-target: PEB walk → resolve kernel32 → self-map",
            },
            new[]
            {
                "RWX private allocation, no LoadLibrary, no Image Loaded event",
                "Remote thread start in private memory",
                "In-target PEB walk to resolve APIs (no static imports yet)",
                "Unbacked executable memory, same as manual map",
            },
            "Self-contained: the loader travels inside the DLL. Footprint is close to manual " +
            "mapping; the injector side is tiny."),
    };

    public static DetectionProfile? For(string methodId) =>
        Map.TryGetValue(methodId, out var profile) ? profile : null;
}
