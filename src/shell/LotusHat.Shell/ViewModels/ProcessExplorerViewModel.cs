using System.Collections.ObjectModel;
using LotusHat.Shell.Interop;
using LotusHat.Shell.Models;
using LotusHat.Shell.Mvvm;

namespace LotusHat.Shell.ViewModels;

/// <summary>Browse processes and the modules loaded in a selected one; eject a module.</summary>
public sealed class ProcessExplorerViewModel : ObservableObject
{
    private readonly List<ProcessEntry> _all = new();
    private ProcessEntry? _selectedProcess;
    private ModuleEntry? _selectedModule;
    private string _filter = string.Empty;
    private string _status = "Ready.";

    public ProcessExplorerViewModel()
    {
        Processes = new ObservableCollection<ProcessEntry>();
        Modules = new ObservableCollection<ModuleEntry>();

        RefreshCommand = new RelayCommand(Refresh, () => EngineReady);
        EjectCommand = new AsyncRelayCommand(EjectAsync,
            () => EngineReady && SelectedProcess is not null && SelectedModule is not null);

        EngineReady = NativeEngine.Probe(out _);
        if (EngineReady)
        {
            Refresh();
        }
        else
        {
            Status = "LotusHatCore.dll not found — build the native engine first.";
        }
    }

    public ObservableCollection<ProcessEntry> Processes { get; }
    public ObservableCollection<ModuleEntry> Modules { get; }

    public RelayCommand RefreshCommand { get; }
    public AsyncRelayCommand EjectCommand { get; }

    public bool EngineReady { get; }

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

    public ProcessEntry? SelectedProcess
    {
        get => _selectedProcess;
        set
        {
            if (SetProperty(ref _selectedProcess, value))
            {
                LoadModules();
            }
        }
    }

    public ModuleEntry? SelectedModule
    {
        get => _selectedModule;
        set => SetProperty(ref _selectedModule, value);
    }

    public string Status
    {
        get => _status;
        private set => SetProperty(ref _status, value);
    }

    private void Refresh()
    {
        _all.Clear();
        _all.AddRange(NativeEngine.EnumerateProcesses());
        ApplyFilter();
        Status = $"{_all.Count} processes.";
    }

    private void ApplyFilter()
    {
        Processes.Clear();
        foreach (var p in _all)
        {
            if (string.IsNullOrWhiteSpace(Filter) ||
                p.Name.Contains(Filter, StringComparison.OrdinalIgnoreCase) ||
                p.Pid.ToString().Contains(Filter))
            {
                Processes.Add(p);
            }
        }
    }

    private void LoadModules()
    {
        Modules.Clear();
        SelectedModule = null;
        if (SelectedProcess is null)
        {
            return;
        }
        foreach (var m in NativeEngine.EnumerateModules(SelectedProcess.Pid))
        {
            Modules.Add(m);
        }
        Status = SelectedProcess.Accessible
            ? $"{Modules.Count} modules in {SelectedProcess.Name}."
            : $"{SelectedProcess.Name} — limited access; module list may be empty.";
    }

    private async Task EjectAsync()
    {
        if (SelectedProcess is null || SelectedModule is null)
        {
            return;
        }
        var pid = SelectedProcess.Pid;
        var module = SelectedModule;
        Status = $"Ejecting {module.Name}…";

        var (ok, error) = await Task.Run(() =>
        {
            bool success = NativeEngine.EjectModule(pid, module.BaseAddress, out string err);
            return (success, err);
        });

        Status = ok ? $"Ejected {module.Name}." : $"Eject failed: {error}";
        LoadModules();
    }
}
