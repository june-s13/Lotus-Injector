using System.Collections.ObjectModel;
using LotusHat.Shell.Interop;
using LotusHat.Shell.Mvvm;

namespace LotusHat.Shell.ViewModels;

/// <summary>One entry in the left navigation rail.</summary>
public sealed class NavPage
{
    public NavPage(string title, string glyph, object viewModel)
    {
        Title = title;
        Glyph = glyph;
        ViewModel = viewModel;
    }

    public string Title { get; }
    public string Glyph { get; } // a single character used as a simple icon
    public object ViewModel { get; }
}

/// <summary>Root view-model: owns the navigation and the window chrome text.</summary>
public sealed class MainViewModel : ObservableObject
{
    private NavPage? _selectedPage;

    public MainViewModel()
    {
        string version = NativeEngine.Probe(out string v) ? v : "2.0.0";
        Title = $"LotusHat {version}";

        Pages = new ObservableCollection<NavPage>
        {
            new("Injector", "⌁", new InjectorViewModel()),
            new("Process Explorer", "☰", new ProcessExplorerViewModel()),
            new("PE Inspector", "❖", new PeInspectorViewModel()),
            new("Detection Lab", "◎", new DetectionLabViewModel()),
            new("Playbooks", "▤", new PlaybookViewModel()),
        };

        SelectedPage = Pages.FirstOrDefault();
    }

    public string Title { get; }

    public ObservableCollection<NavPage> Pages { get; }

    public NavPage? SelectedPage
    {
        get => _selectedPage;
        set => SetProperty(ref _selectedPage, value);
    }
}
