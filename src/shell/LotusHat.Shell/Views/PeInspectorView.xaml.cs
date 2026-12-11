using System.Windows;
using System.Windows.Controls;
using LotusHat.Shell.ViewModels;
using Microsoft.Win32;

namespace LotusHat.Shell.Views;

public partial class PeInspectorView : UserControl
{
    public PeInspectorView()
    {
        InitializeComponent();
    }

    private void OnBrowse(object sender, RoutedEventArgs e)
    {
        if (DataContext is not PeInspectorViewModel vm)
        {
            return;
        }
        var dialog = new OpenFileDialog
        {
            Title = "Choose a PE file to inspect",
            Filter = "Executables and libraries (*.dll;*.exe)|*.dll;*.exe|All files (*.*)|*.*",
            CheckFileExists = true,
        };
        if (dialog.ShowDialog() == true)
        {
            vm.DllPath = dialog.FileName;
        }
    }
}
