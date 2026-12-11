using LotusHat.Shell.Mvvm;

namespace LotusHat.Shell.ViewModels;

/// <summary>A module that isn't wired up yet (Phase 3). Shows what's coming.</summary>
public sealed class PlaceholderViewModel : ObservableObject
{
    public PlaceholderViewModel(string title, string description, IEnumerable<string> plannedFeatures)
    {
        Title = title;
        Description = description;
        PlannedFeatures = plannedFeatures.ToList();
    }

    public string Title { get; }
    public string Description { get; }
    public IReadOnlyList<string> PlannedFeatures { get; }
}
