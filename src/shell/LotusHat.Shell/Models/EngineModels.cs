namespace LotusHat.Shell.Models;

public enum Architecture
{
    Unknown,
    X86,
    X64,
}

public static class ArchitectureExtensions
{
    public static string Display(this Architecture arch) => arch switch
    {
        Architecture.X86 => "x86",
        Architecture.X64 => "x64",
        _ => "unknown",
    };
}

/// <summary>Metadata for one injection technique, from the native registry.</summary>
public sealed record InjectionMethodInfo(
    string Id,
    string Name,
    string Summary,
    bool ManualMapping,
    bool NeedsGuiThread);

/// <summary>A running process, as seen by the engine.</summary>
public sealed record ProcessEntry(
    uint Pid,
    string Name,
    string Path,
    Architecture Arch,
    bool Accessible);

/// <summary>A module mapped into a process.</summary>
public sealed record ModuleEntry(
    string Name,
    string Path,
    ulong BaseAddress,
    uint Size);

/// <summary>The outcome of an injection attempt.</summary>
public sealed record InjectionOutcome(
    bool Success,
    ulong RemoteBase,
    ulong ElapsedMs,
    string Message);

/// <summary>One PE section, with decoded protection flags.</summary>
public sealed record PeSection(
    string Name,
    uint VirtualAddress,
    uint VirtualSize,
    uint RawSize,
    uint Characteristics)
{
    private const uint ExecuteFlag = 0x2000_0000;
    private const uint ReadFlag = 0x4000_0000;
    private const uint WriteFlag = 0x8000_0000;

    public string Flags =>
        $"{((Characteristics & ReadFlag) != 0 ? 'R' : '-')}" +
        $"{((Characteristics & WriteFlag) != 0 ? 'W' : '-')}" +
        $"{((Characteristics & ExecuteFlag) != 0 ? 'X' : '-')}";

    public string VirtualAddressHex => $"0x{VirtualAddress:X8}";
}

/// <summary>One imported symbol, flattened to (module, function).</summary>
public sealed record PeImport(string Module, string Function);

/// <summary>Everything the PE Inspector shows about a file.</summary>
public sealed record PeInfo(
    bool Is64,
    bool IsDll,
    uint SizeOfImage,
    ulong PreferredBase,
    uint EntryPointRva,
    IReadOnlyList<PeSection> Sections,
    IReadOnlyList<PeImport> Imports,
    IReadOnlyList<string> Exports);
