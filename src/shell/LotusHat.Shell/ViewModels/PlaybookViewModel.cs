using System.Collections.ObjectModel;
using System.IO;
using System.Text;
using System.Text.Json;
using LotusHat.Shell.Interop;
using LotusHat.Shell.Models;
using LotusHat.Shell.Mvvm;

namespace LotusHat.Shell.ViewModels;

/// <summary>
/// Load a JSON playbook of authorized-test steps, run them against resolved
/// targets, and export a timestamped HTML engagement report.
/// </summary>
public sealed class PlaybookViewModel : ObservableObject
{
    private static readonly JsonSerializerOptions JsonOptions = new()
    {
        PropertyNameCaseInsensitive = true,
    };

    private Playbook? _current;
    private string _playbookPath = string.Empty;
    private string _summary = "Load a .json playbook to begin.";
    private string _status = string.Empty;
    private bool _hasResults;

    public PlaybookViewModel()
    {
        Steps = new ObservableCollection<PlaybookStepRow>();
        EngineReady = NativeEngine.Probe(out _);
        RunCommand = new AsyncRelayCommand(RunAsync,
            () => EngineReady && _current is not null && Steps.Count > 0);
        if (!EngineReady)
        {
            _status = "LotusHatCore.dll not found — build the native engine first.";
        }
    }

    public ObservableCollection<PlaybookStepRow> Steps { get; }
    public AsyncRelayCommand RunCommand { get; }
    public bool EngineReady { get; }

    public string PlaybookPath
    {
        get => _playbookPath;
        private set => SetProperty(ref _playbookPath, value);
    }

    public string Summary
    {
        get => _summary;
        private set => SetProperty(ref _summary, value);
    }

    public string Status
    {
        get => _status;
        private set => SetProperty(ref _status, value);
    }

    public bool HasResults
    {
        get => _hasResults;
        private set => SetProperty(ref _hasResults, value);
    }

    /// <summary>Load and parse a playbook file (called by the view after Browse).</summary>
    public void Load(string path)
    {
        try
        {
            string json = File.ReadAllText(path);
            var playbook = JsonSerializer.Deserialize<Playbook>(json, JsonOptions);
            if (playbook is null)
            {
                Status = "Could not parse playbook.";
                return;
            }
            _current = playbook;
            PlaybookPath = path;
            Steps.Clear();
            foreach (var step in playbook.Steps)
            {
                Steps.Add(new PlaybookStepRow(step));
            }
            HasResults = false;
            Summary = $"{playbook.Name} — {Steps.Count} step(s). {playbook.Description}";
            Status = "Loaded. Review the steps, then Run.";
        }
        catch (Exception ex)
        {
            Status = "Load failed: " + ex.Message;
        }
    }

    private async Task RunAsync()
    {
        if (_current is null)
        {
            return;
        }
        Status = "Running playbook…";
        foreach (var row in Steps)
        {
            row.Status = "running";
            row.Detail = string.Empty;

            uint pid = await Task.Run(() => ResolvePid(row.Target));
            if (pid == 0)
            {
                row.Status = "skipped";
                row.Detail = $"No process matching '{row.Target}'.";
                continue;
            }

            var outcome = await Task.Run(() =>
                NativeEngine.Inject(pid, row.Dll, row.Method, 10_000, true, false));

            row.Status = outcome.Success ? "ok" : "failed";
            row.Detail = $"PID {pid}: {outcome.Message} [{outcome.ElapsedMs} ms]";
        }
        HasResults = true;
        Status = "Playbook complete. You can export a report.";
    }

    private static uint ResolvePid(string processName)
    {
        foreach (var p in NativeEngine.EnumerateProcesses())
        {
            if (p.Name.Equals(processName, StringComparison.OrdinalIgnoreCase))
            {
                return p.Pid;
            }
        }
        return 0;
    }

    /// <summary>Build a self-contained HTML engagement report (saved by the view).</summary>
    public string BuildReportHtml()
    {
        var sb = new StringBuilder();
        string name = _current?.Name ?? "Playbook";
        sb.Append("<!doctype html><html><head><meta charset=\"utf-8\"><title>");
        sb.Append(WebEncode(name));
        sb.Append(" — LotusHat report</title><style>")
          .Append("body{font:14px/1.5 Segoe UI,system-ui,sans-serif;background:#161b1e;color:#e2ece9;margin:40px;}")
          .Append("h1{color:#56c498;} .muted{color:#6e827e;} table{border-collapse:collapse;width:100%;margin-top:16px;}")
          .Append("th,td{text-align:left;padding:8px 10px;border-bottom:1px solid #2c373b;}")
          .Append(".ok{color:#56c498;} .failed{color:#ec8cb4;} .skipped{color:#e0b468;}")
          .Append(".banner{background:#212a2e;border-radius:8px;padding:12px 16px;margin:16px 0;}")
          .Append("</style></head><body>");
        sb.Append("<h1>LotusHat engagement report</h1>");
        sb.Append("<div class=\"muted\">").Append(WebEncode(name)).Append("</div>");
        sb.Append("<div class=\"banner\">Generated ")
          .Append(DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss"))
          .Append(". Authorized security testing only — see SECURITY.md.</div>");
        if (!string.IsNullOrWhiteSpace(_current?.Description))
        {
            sb.Append("<p>").Append(WebEncode(_current!.Description)).Append("</p>");
        }
        sb.Append("<table><tr><th>Step</th><th>Target</th><th>Method</th><th>Result</th>"
                  + "<th>Detail</th></tr>");
        foreach (var row in Steps)
        {
            sb.Append("<tr><td>").Append(WebEncode(row.Name))
              .Append("</td><td>").Append(WebEncode(row.Target))
              .Append("</td><td>").Append(WebEncode(row.Method))
              .Append("</td><td class=\"").Append(row.Status).Append("\">").Append(row.Status)
              .Append("</td><td>").Append(WebEncode(row.Detail)).Append("</td></tr>");
        }
        sb.Append("</table></body></html>");
        return sb.ToString();
    }

    private static string WebEncode(string s) => s
        .Replace("&", "&amp;").Replace("<", "&lt;").Replace(">", "&gt;");
}
