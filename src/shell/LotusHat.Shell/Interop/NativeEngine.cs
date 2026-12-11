using System.Runtime.InteropServices;
using System.Text;
using LotusHat.Shell.Models;

namespace LotusHat.Shell.Interop;

/// <summary>
/// Managed wrapper over LotusHatCore.dll (the native C ABI). All P/Invoke lives
/// here; the rest of the app sees only plain C# types. Strings cross as UTF-8.
/// </summary>
public static class NativeEngine
{
    private const string Dll = "LotusHatCore.dll";

    // ---- raw imports ----------------------------------------------------
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern IntPtr LotusHat_Version();

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern IntPtr LotusHat_ProductName();

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern int LotusHat_IsX64Build();

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern int LotusHat_MethodCount();

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern int LotusHat_MethodInfo(int index, byte[]? id, int idCap, byte[]? name,
        int nameCap, byte[]? summary, int summaryCap, out int manualMapping, out int needsGuiThread);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern IntPtr LotusHat_ProcessesCreate();

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern int LotusHat_ProcessesCount(IntPtr snapshot);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern int LotusHat_ProcessesGet(IntPtr snapshot, int index, out uint pid,
        byte[]? name, int nameCap, byte[]? path, int pathCap, out int arch, out int accessible);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern void LotusHat_ProcessesFree(IntPtr snapshot);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern IntPtr LotusHat_ModulesCreate(uint pid);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern int LotusHat_ModulesCount(IntPtr snapshot);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern int LotusHat_ModulesGet(IntPtr snapshot, int index, byte[]? name,
        int nameCap, byte[]? path, int pathCap, out ulong baseAddr, out uint size);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern void LotusHat_ModulesFree(IntPtr snapshot);

    [StructLayout(LayoutKind.Sequential)]
    private struct NativeInjectRequest
    {
        public uint Pid;
        public IntPtr DllPathUtf8;  // owned by caller
        public IntPtr MethodIdUtf8; // owned by caller
        public uint TimeoutMs;
        public int CallEntryPoint;
        public int EraseHeaders;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct NativeInjectResult
    {
        public int Success;
        public ulong RemoteBase;
        public ulong ElapsedMs;
        [MarshalAs(UnmanagedType.ByValArray, SizeConst = 512)]
        public byte[] Message;
    }

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern void LotusHat_Inject(ref NativeInjectRequest request,
        ref NativeInjectResult result);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern int LotusHat_EjectModule(uint pid, ulong moduleBase, byte[] err,
        int errCap);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern IntPtr LotusHat_PeInspect(
        [MarshalAs(UnmanagedType.LPUTF8Str)] string pathUtf8, byte[] err, int errCap);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern int LotusHat_PeIs64(IntPtr pe);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern int LotusHat_PeIsDll(IntPtr pe);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern uint LotusHat_PeSizeOfImage(IntPtr pe);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern ulong LotusHat_PePreferredBase(IntPtr pe);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern uint LotusHat_PeEntryPointRva(IntPtr pe);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern int LotusHat_PeSectionCount(IntPtr pe);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern int LotusHat_PeSectionGet(IntPtr pe, int index, byte[]? name, int nameCap,
        out uint virtualAddress, out uint virtualSize, out uint rawSize, out uint characteristics);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern int LotusHat_PeImportCount(IntPtr pe);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern int LotusHat_PeImportGet(IntPtr pe, int index, byte[]? module,
        int moduleCap, byte[]? function, int functionCap);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern int LotusHat_PeExportCount(IntPtr pe);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern int LotusHat_PeExportGet(IntPtr pe, int index, byte[]? name, int nameCap);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern void LotusHat_PeFree(IntPtr pe);

    // ---- helpers --------------------------------------------------------
    private static string Utf8(byte[] buffer)
    {
        int len = Array.IndexOf(buffer, (byte)0);
        if (len < 0)
        {
            len = buffer.Length;
        }
        return Encoding.UTF8.GetString(buffer, 0, len);
    }

    private static Architecture ToArch(int code) => code switch
    {
        1 => Architecture.X86,
        2 => Architecture.X64,
        _ => Architecture.Unknown,
    };

    // ---- public surface -------------------------------------------------

    /// <summary>True if the native DLL is present and callable.</summary>
    public static bool Probe(out string version)
    {
        version = string.Empty;
        try
        {
            version = Marshal.PtrToStringUTF8(LotusHat_Version()) ?? string.Empty;
            return true;
        }
        catch (DllNotFoundException)
        {
            return false;
        }
        catch (BadImageFormatException)
        {
            // Arch mismatch between shell and native DLL (x86 vs x64).
            return false;
        }
    }

    public static string Version() => Marshal.PtrToStringUTF8(LotusHat_Version()) ?? "?";
    public static string ProductName() => Marshal.PtrToStringUTF8(LotusHat_ProductName()) ?? "LotusHat";
    public static bool IsX64Build() => LotusHat_IsX64Build() != 0;

    public static IReadOnlyList<InjectionMethodInfo> GetMethods()
    {
        var methods = new List<InjectionMethodInfo>();
        int count = LotusHat_MethodCount();
        for (int i = 0; i < count; i++)
        {
            var id = new byte[64];
            var name = new byte[96];
            var summary = new byte[512];
            if (LotusHat_MethodInfo(i, id, id.Length, name, name.Length, summary, summary.Length,
                    out int manual, out int gui) != 0)
            {
                methods.Add(new InjectionMethodInfo(Utf8(id), Utf8(name), Utf8(summary),
                    manual != 0, gui != 0));
            }
        }
        return methods;
    }

    public static IReadOnlyList<ProcessEntry> EnumerateProcesses()
    {
        var result = new List<ProcessEntry>();
        IntPtr snapshot = LotusHat_ProcessesCreate();
        if (snapshot == IntPtr.Zero)
        {
            return result;
        }
        try
        {
            int count = LotusHat_ProcessesCount(snapshot);
            for (int i = 0; i < count; i++)
            {
                var name = new byte[260];
                var path = new byte[520];
                if (LotusHat_ProcessesGet(snapshot, i, out uint pid, name, name.Length, path,
                        path.Length, out int arch, out int accessible) != 0)
                {
                    result.Add(new ProcessEntry(pid, Utf8(name), Utf8(path), ToArch(arch),
                        accessible != 0));
                }
            }
        }
        finally
        {
            LotusHat_ProcessesFree(snapshot);
        }
        return result;
    }

    public static IReadOnlyList<ModuleEntry> EnumerateModules(uint pid)
    {
        var result = new List<ModuleEntry>();
        IntPtr snapshot = LotusHat_ModulesCreate(pid);
        if (snapshot == IntPtr.Zero)
        {
            return result;
        }
        try
        {
            int count = LotusHat_ModulesCount(snapshot);
            for (int i = 0; i < count; i++)
            {
                var name = new byte[260];
                var path = new byte[520];
                if (LotusHat_ModulesGet(snapshot, i, name, name.Length, path, path.Length,
                        out ulong baseAddr, out uint size) != 0)
                {
                    result.Add(new ModuleEntry(Utf8(name), Utf8(path), baseAddr, size));
                }
            }
        }
        finally
        {
            LotusHat_ModulesFree(snapshot);
        }
        return result;
    }

    /// <summary>
    /// Perform an injection. Blocking — call from a background thread.
    /// </summary>
    public static InjectionOutcome Inject(uint pid, string dllPath, string methodId,
        uint timeoutMs, bool callEntryPoint, bool eraseHeaders)
    {
        IntPtr dll = Marshal.StringToCoTaskMemUTF8(dllPath);
        IntPtr method = Marshal.StringToCoTaskMemUTF8(methodId);
        try
        {
            var request = new NativeInjectRequest
            {
                Pid = pid,
                DllPathUtf8 = dll,
                MethodIdUtf8 = method,
                TimeoutMs = timeoutMs,
                CallEntryPoint = callEntryPoint ? 1 : 0,
                EraseHeaders = eraseHeaders ? 1 : 0,
            };
            var result = new NativeInjectResult { Message = new byte[512] };
            LotusHat_Inject(ref request, ref result);
            return new InjectionOutcome(result.Success != 0, result.RemoteBase, result.ElapsedMs,
                Utf8(result.Message));
        }
        finally
        {
            Marshal.FreeCoTaskMem(dll);
            Marshal.FreeCoTaskMem(method);
        }
    }

    /// <summary>Unload a module from a process by base address (remote FreeLibrary).</summary>
    public static bool EjectModule(uint pid, ulong moduleBase, out string error)
    {
        var err = new byte[512];
        int ok = LotusHat_EjectModule(pid, moduleBase, err, err.Length);
        error = ok != 0 ? string.Empty : Utf8(err);
        return ok != 0;
    }

    /// <summary>
    /// Parse a PE file and read everything the inspector shows. Returns null and
    /// fills <paramref name="error"/> if the file is not a valid PE.
    /// </summary>
    public static PeInfo? InspectPe(string path, out string error)
    {
        error = string.Empty;
        var err = new byte[512];
        IntPtr pe = LotusHat_PeInspect(path, err, err.Length);
        if (pe == IntPtr.Zero)
        {
            error = Utf8(err);
            return null;
        }
        try
        {
            var sections = new List<PeSection>();
            int sectionCount = LotusHat_PeSectionCount(pe);
            for (int i = 0; i < sectionCount; i++)
            {
                var name = new byte[16];
                if (LotusHat_PeSectionGet(pe, i, name, name.Length, out uint va, out uint vsize,
                        out uint raw, out uint chars) != 0)
                {
                    sections.Add(new PeSection(Utf8(name), va, vsize, raw, chars));
                }
            }

            var imports = new List<PeImport>();
            int importCount = LotusHat_PeImportCount(pe);
            for (int i = 0; i < importCount; i++)
            {
                var module = new byte[260];
                var function = new byte[260];
                if (LotusHat_PeImportGet(pe, i, module, module.Length, function, function.Length)
                    != 0)
                {
                    imports.Add(new PeImport(Utf8(module), Utf8(function)));
                }
            }

            var exports = new List<string>();
            int exportCount = LotusHat_PeExportCount(pe);
            for (int i = 0; i < exportCount; i++)
            {
                var name = new byte[260];
                if (LotusHat_PeExportGet(pe, i, name, name.Length) != 0)
                {
                    exports.Add(Utf8(name));
                }
            }

            return new PeInfo(LotusHat_PeIs64(pe) != 0, LotusHat_PeIsDll(pe) != 0,
                LotusHat_PeSizeOfImage(pe), LotusHat_PePreferredBase(pe),
                LotusHat_PeEntryPointRva(pe), sections, imports, exports);
        }
        finally
        {
            LotusHat_PeFree(pe);
        }
    }
}
