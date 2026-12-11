using System.Collections.ObjectModel;
using System.IO;
using System.Security.Cryptography;
using LotusHat.Shell.Interop;
using LotusHat.Shell.Models;
using LotusHat.Shell.Mvvm;

namespace LotusHat.Shell.ViewModels;

/// <summary>Inspect a DLL/EXE: headers and sections from the engine; hashes and
/// entropy computed here in managed code.</summary>
public sealed class PeInspectorViewModel : ObservableObject
{
    private string _dllPath = string.Empty;
    private string _summary = string.Empty;
    private string _hashes = string.Empty;
    private string _status = "Choose a PE file to inspect.";

    public PeInspectorViewModel()
    {
        Sections = new ObservableCollection<PeSection>();
        Imports = new ObservableCollection<PeImport>();
        Exports = new ObservableCollection<string>();

        EngineReady = NativeEngine.Probe(out _);
        InspectCommand = new AsyncRelayCommand(InspectAsync,
            () => EngineReady && !string.IsNullOrWhiteSpace(DllPath));
        if (!EngineReady)
        {
            Status = "LotusHatCore.dll not found — build the native engine first.";
        }
    }

    public ObservableCollection<PeSection> Sections { get; }
    public ObservableCollection<PeImport> Imports { get; }
    public ObservableCollection<string> Exports { get; }

    public AsyncRelayCommand InspectCommand { get; }
    public bool EngineReady { get; }

    public string DllPath
    {
        get => _dllPath;
        set => SetProperty(ref _dllPath, value);
    }

    public string Summary
    {
        get => _summary;
        private set => SetProperty(ref _summary, value);
    }

    public string Hashes
    {
        get => _hashes;
        private set => SetProperty(ref _hashes, value);
    }

    public string Status
    {
        get => _status;
        private set => SetProperty(ref _status, value);
    }

    private async Task InspectAsync()
    {
        string path = DllPath;
        Status = "Inspecting…";
        Sections.Clear();
        Imports.Clear();
        Exports.Clear();
        Summary = string.Empty;
        Hashes = string.Empty;

        var (info, error, hashes) = await Task.Run(() =>
        {
            PeInfo? parsed = NativeEngine.InspectPe(path, out string err);
            string h = string.Empty;
            if (parsed is not null)
            {
                try
                {
                    byte[] bytes = File.ReadAllBytes(path);
                    double entropy = Entropy(bytes);
                    h = $"Size    {bytes.Length:N0} bytes\n" +
                        $"SHA-256 {Convert.ToHexString(SHA256.HashData(bytes))}\n" +
                        $"MD5     {Convert.ToHexString(MD5.HashData(bytes))}\n" +
                        $"Entropy {entropy:F3} / 8.0" +
                        (entropy > 7.2 ? "  (high — possibly packed/encrypted)" : string.Empty);
                }
                catch (Exception ex)
                {
                    h = "Hashing failed: " + ex.Message;
                }
            }
            return (parsed, err, h);
        });

        if (info is null)
        {
            Status = "Not a valid PE: " + error;
            return;
        }

        Summary =
            $"{(info.Is64 ? "64-bit" : "32-bit")}  ·  {(info.IsDll ? "DLL" : "EXE")}  ·  " +
            $"SizeOfImage 0x{info.SizeOfImage:X}  ·  Entry RVA 0x{info.EntryPointRva:X}  ·  " +
            $"Preferred base 0x{info.PreferredBase:X}";
        Hashes = hashes;

        foreach (var s in info.Sections)
        {
            Sections.Add(s);
        }
        foreach (var i in info.Imports)
        {
            Imports.Add(i);
        }
        foreach (var e in info.Exports)
        {
            Exports.Add(e);
        }
        Status = $"{info.Sections.Count} sections · {info.Imports.Count} imports · " +
                 $"{info.Exports.Count} exports.";
    }

    private static double Entropy(byte[] data)
    {
        if (data.Length == 0)
        {
            return 0;
        }
        var counts = new int[256];
        foreach (byte b in data)
        {
            counts[b]++;
        }
        double entropy = 0;
        foreach (int count in counts)
        {
            if (count == 0)
            {
                continue;
            }
            double p = (double)count / data.Length;
            entropy -= p * Math.Log2(p);
        }
        return entropy;
    }
}
