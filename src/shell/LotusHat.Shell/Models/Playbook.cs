using LotusHat.Shell.Mvvm;

namespace LotusHat.Shell.Models;

/// <summary>One scenario step in a playbook (JSON on disk).</summary>
public sealed class PlaybookStep
{
    public string Name { get; set; } = "Step";
    public string Process { get; set; } = string.Empty; // target process name, e.g. "notepad.exe"
    public string Dll { get; set; } = string.Empty;
    public string Method { get; set; } = "create-remote-thread";
}

/// <summary>A named, ordered set of authorized-test steps.</summary>
public sealed class Playbook
{
    public string Name { get; set; } = "Untitled playbook";
    public string Description { get; set; } = string.Empty;
    public List<PlaybookStep> Steps { get; set; } = new();
}

/// <summary>A live, bindable row tracking one step's execution state.</summary>
public sealed class PlaybookStepRow : ObservableObject
{
    private string _status = "pending";
    private string _detail = string.Empty;

    public PlaybookStepRow(PlaybookStep step)
    {
        Name = step.Name;
        Target = step.Process;
        Method = step.Method;
        Dll = step.Dll;
    }

    public string Name { get; }
    public string Target { get; }
    public string Method { get; }
    public string Dll { get; }

    public string Status
    {
        get => _status;
        set => SetProperty(ref _status, value);
    }

    public string Detail
    {
        get => _detail;
        set => SetProperty(ref _detail, value);
    }
}
