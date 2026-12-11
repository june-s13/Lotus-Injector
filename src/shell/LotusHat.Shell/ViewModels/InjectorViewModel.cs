using System.Collections.ObjectModel;
using LotusHat.Shell.Interop;
using LotusHat.Shell.Models;
using LotusHat.Shell.Mvvm;

namespace LotusHat.Shell.ViewModels;

/// <summary>The injector module: pick a target, a DLL, a method, inject.</summary>
public sealed class InjectorViewModel : ObservableObject
{
    private readonly List<ProcessEntry> _allProcesses = new();

    private ProcessEntry? _selectedProcess;
    private InjectionMethodInfo? _selectedMethod;
    private string _filter = string.Empty;
    private string _dllPath = string.Empty;
    private bool _callEntryPoint = true;
    private bool _eraseHeaders;
    private int _timeoutMs = 10_000;
    private bool _isBusy;
    private string _status = "Ready.";

    public InjectorViewModel()
    {
        Processes = new ObservableCollection<ProcessEntry>();
        Methods = new ObservableCollection<InjectionMethodInfo>();
        Log = new ObservableCollection<string>();

        RefreshCommand = new RelayCommand(RefreshProcesses, () => EngineReady);
        InjectCommand = new AsyncRelayCommand(InjectAsync, CanInject);

        EngineReady = NativeEngine.Probe(out string version);
        if (EngineReady)
        {
            EngineBanner = $"Engine {version} ({(NativeEngine.IsX64Build() ? "x64" : "x86")})";
            foreach (var m in NativeEngine.GetMethods())
            {
                Methods.Add(m);
            }
            SelectedMethod = Methods.FirstOrDefault();
            RefreshProcesses();
        }
        else
        {
            EngineBanner = "LotusHatCore.dll not found — build the native engine and place it " +
                           "beside LotusHat.exe.";
            Status = EngineBanner;
        }
    }

    public ObservableCollection<ProcessEntry> Processes { get; }
    public ObservableCollection<InjectionMethodInfo> Methods { get; }
    public ObservableCollection<string> Log { get; }

    public RelayCommand RefreshCommand { get; }
    public AsyncRelayCommand InjectCommand { get; }

    public bool EngineReady { get; }
    public string EngineBanner { get; } = string.Empty;

    public ProcessEntry? SelectedProcess
    {
        get => _selectedProcess;
        set
        {
            if (SetProperty(ref _selectedProcess, value))
            {
                OnPropertyChanged(nameof(ArchWarning));
            }
        }
    }

    public InjectionMethodInfo? SelectedMethod
    {
        get => _selectedMethod;
        set
        {
            if (SetProperty(ref _selectedMethod, value))
            {
                OnPropertyChanged(nameof(SelectedMethodSummary));
            }
        }
    }

    public string SelectedMethodSummary => SelectedMethod?.Summary ?? string.Empty;

    public string Filter
    {
        get => _filter;
        set
        {
            if (SetProperty(ref _filter, value))
            {
                ApplyFilter();
            }
        }
    }

    public string DllPath
    {
        get => _dllPath;
        set => SetProperty(ref _dllPath, value);
    }

    public bool CallEntryPoint
    {
        get => _callEntryPoint;
        set => SetProperty(ref _callEntryPoint, value);
    }

    public bool EraseHeaders
    {
        get => _eraseHeaders;
        set => SetProperty(ref _eraseHeaders, value);
    }

    public int TimeoutMs
    {
        get => _timeoutMs;
        set => SetProperty(ref _timeoutMs, value);
    }

    public bool IsBusy
    {
        get => _isBusy;
        private set => SetProperty(ref _isBusy, value);
    }

    public string Status
    {
        get => _status;
        private set => SetProperty(ref _status, value);
    }

    /// <summary>Non-empty when the selected target's arch differs from this build.</summary>
    public string ArchWarning
    {
        get
        {
            if (!EngineReady || SelectedProcess is null ||
                SelectedProcess.Arch == Architecture.Unknown)
            {
                return string.Empty;
            }
            var self = NativeEngine.IsX64Build() ? Architecture.X64 : Architecture.X86;
            return SelectedProcess.Arch == self
                ? string.Empty
                : $"Target is {SelectedProcess.Arch.Display()} — run the " +
                  $"{SelectedProcess.Arch.Display()} LotusHat build to inject it.";
        }
    }

    private bool CanInject() =>
        EngineReady && !IsBusy && SelectedProcess is not null && SelectedMethod is not null &&
        !string.IsNullOrWhiteSpace(DllPath);

    private void RefreshProcesses()
    {
        _allProcesses.Clear();
        _allProcesses.AddRange(NativeEngine.EnumerateProcesses());
        ApplyFilter();
        Status = $"{_allProcesses.Count} processes.";
    }

    private void ApplyFilter()
    {
        Processes.Clear();
        foreach (var p in _allProcesses)
        {
            if (string.IsNullOrWhiteSpace(Filter) ||
                p.Name.Contains(Filter, StringComparison.OrdinalIgnoreCase) ||
                p.Pid.ToString().Contains(Filter))
            {
                Processes.Add(p);
            }
        }
    }

    private async Task InjectAsync()
    {
        if (SelectedProcess is null || SelectedMethod is null)
        {
            return;
        }
        var target = SelectedProcess;
        var method = SelectedMethod;
        var dll = DllPath;

        IsBusy = true;
        Status = $"Injecting via {method.Name}…";
        try
        {
            var outcome = await Task.Run(() => NativeEngine.Inject(target.Pid, dll, method.Id,
                (uint)TimeoutMs, CallEntryPoint, EraseHeaders));

            Status = outcome.Message;
            string tag = outcome.Success ? "OK " : "ERR";
            string at = outcome.Success && outcome.RemoteBase != 0
                ? $" @ 0x{outcome.RemoteBase:X}"
                : string.Empty;
            Log.Insert(0, $"{DateTime.Now:HH:mm:ss}  {tag}  {method.Name} → {target.Name} " +
                          $"({target.Pid}): {outcome.Message}{at}  [{outcome.ElapsedMs} ms]");
        }
        catch (Exception ex)
        {
            Status = "Error: " + ex.Message;
            Log.Insert(0, $"{DateTime.Now:HH:mm:ss}  ERR  {ex.Message}");
        }
        finally
        {
            IsBusy = false;
        }
    }
}
