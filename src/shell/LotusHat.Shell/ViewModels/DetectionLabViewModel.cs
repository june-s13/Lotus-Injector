using System.Collections.ObjectModel;
using LotusHat.Shell.Interop;
using LotusHat.Shell.Models;
using LotusHat.Shell.Mvvm;

namespace LotusHat.Shell.ViewModels;

/// <summary>
/// Blue-team view: for each method, the call sequence and what a defender sees;
/// plus a live run that actually performs it and logs the real outcome.
/// </summary>
public sealed class DetectionLabViewModel : ObservableObject
{
    private InjectionMethodInfo? _selectedMethod;
    private string _notes = string.Empty;
    private string _pidText = string.Empty;
    private string _dllPath = string.Empty;
    private string _status = "Select a method to see its telemetry profile.";

    public DetectionLabViewModel()
    {
        Methods = new ObservableCollection<InjectionMethodInfo>();
        CallSequence = new ObservableCollection<string>();
        Observables = new ObservableCollection<string>();
        RunLog = new ObservableCollection<string>();

        EngineReady = NativeEngine.Probe(out _);
        RunCommand = new AsyncRelayCommand(RunAsync, CanRun);

        if (EngineReady)
        {
            foreach (var m in NativeEngine.GetMethods())
            {
                Methods.Add(m);
            }
            SelectedMethod = Methods.FirstOrDefault();
        }
        else
        {
            Status = "LotusHatCore.dll not found — build the native engine first.";
        }
    }

    public ObservableCollection<InjectionMethodInfo> Methods { get; }
    public ObservableCollection<string> CallSequence { get; }
    public ObservableCollection<string> Observables { get; }
    public ObservableCollection<string> RunLog { get; }

    public AsyncRelayCommand RunCommand { get; }
    public bool EngineReady { get; }

    public InjectionMethodInfo? SelectedMethod
    {
        get => _selectedMethod;
        set
        {
            if (SetProperty(ref _selectedMethod, value))
            {
                LoadProfile();
            }
        }
    }

    public string Notes
    {
        get => _notes;
        private set => SetProperty(ref _notes, value);
    }

    public string PidText
    {
        get => _pidText;
        set => SetProperty(ref _pidText, value);
    }

    public string DllPath
    {
        get => _dllPath;
        set => SetProperty(ref _dllPath, value);
    }

    public string Status
    {
        get => _status;
        private set => SetProperty(ref _status, value);
    }

    private void LoadProfile()
    {
        CallSequence.Clear();
        Observables.Clear();
        Notes = string.Empty;
        if (SelectedMethod is null)
        {
            return;
        }
        var profile = DetectionProfiles.For(SelectedMethod.Id);
        if (profile is null)
        {
            Notes = "No telemetry profile for this method yet.";
            return;
        }
        foreach (var call in profile.CallSequence)
        {
            CallSequence.Add(call);
        }
        foreach (var obs in profile.Observables)
        {
            Observables.Add(obs);
        }
        Notes = profile.Notes;
        Status = $"Profile: {SelectedMethod.Name}. Run it below to generate the real telemetry.";
    }

    private bool CanRun() =>
        EngineReady && SelectedMethod is not null && uint.TryParse(PidText, out _) &&
        !string.IsNullOrWhiteSpace(DllPath);

    private async Task RunAsync()
    {
        if (SelectedMethod is null || !uint.TryParse(PidText, out uint pid))
        {
            return;
        }
        var method = SelectedMethod;
        var dll = DllPath;
        Status = $"Running {method.Name} against PID {pid}…";

        var outcome = await Task.Run(() =>
            NativeEngine.Inject(pid, dll, method.Id, 10_000, true, false));

        string tag = outcome.Success ? "OK " : "ERR";
        RunLog.Insert(0, $"{DateTime.Now:HH:mm:ss}  {tag}  {method.Name} → PID {pid}: " +
                         $"{outcome.Message}  [{outcome.ElapsedMs} ms]");
        Status = outcome.Success
            ? "Done — the calls above just executed against the target."
            : "Run failed: " + outcome.Message;
    }
}
