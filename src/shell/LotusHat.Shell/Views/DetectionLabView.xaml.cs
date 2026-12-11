using System.Windows;
using System.Windows.Controls;
using LotusHat.Shell.ViewModels;
using Microsoft.Win32;

namespace LotusHat.Shell.Views;

public partial class DetectionLabView : UserControl
{
    public DetectionLabView()
    {
        InitializeComponent();
    }

    private void OnBrowse(object sender, RoutedEventArgs e)
    {
        if (DataContext is not DetectionLabViewModel vm)
        {
            return;
        }
        var dialog = new OpenFileDialog
        {
            Title = "Choose a DLL",
            Filter = "Dynamic-link libraries (*.dll)|*.dll|All files (*.*)|*.*",
            CheckFileExists = true,
        };
        if (dialog.ShowDialog() == true)
        {
            vm.DllPath = dialog.FileName;
        }
    }
}
