using System.Windows;
using System.Windows.Controls;
using LotusHat.Shell.ViewModels;
using Microsoft.Win32;

namespace LotusHat.Shell.Views;

public partial class InjectorView : UserControl
{
    public InjectorView()
    {
        InitializeComponent();
    }

    // File picking is a classic case where a little code-behind beats a
    // full MVVM dialog service. It just writes the path back to the VM.
    private void OnBrowse(object sender, RoutedEventArgs e)
    {
        if (DataContext is not InjectorViewModel vm)
        {
            return;
        }
        var dialog = new OpenFileDialog
        {
            Title = "Choose a DLL to inject",
            Filter = "Dynamic-link libraries (*.dll)|*.dll|All files (*.*)|*.*",
            CheckFileExists = true,
        };
        if (dialog.ShowDialog() == true)
        {
            vm.DllPath = dialog.FileName;
        }
    }
}
