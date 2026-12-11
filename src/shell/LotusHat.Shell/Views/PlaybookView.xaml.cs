using System.IO;
using System.Windows;
using System.Windows.Controls;
using LotusHat.Shell.ViewModels;
using Microsoft.Win32;

namespace LotusHat.Shell.Views;

public partial class PlaybookView : UserControl
{
    public PlaybookView()
    {
        InitializeComponent();
    }

    private void OnLoad(object sender, RoutedEventArgs e)
    {
        if (DataContext is not PlaybookViewModel vm)
        {
            return;
        }
        var dialog = new OpenFileDialog
        {
            Title = "Load a playbook",
            Filter = "LotusHat playbooks (*.json)|*.json|All files (*.*)|*.*",
            CheckFileExists = true,
        };
        if (dialog.ShowDialog() == true)
        {
            vm.Load(dialog.FileName);
        }
    }

    private void OnExport(object sender, RoutedEventArgs e)
    {
        if (DataContext is not PlaybookViewModel vm)
        {
            return;
        }
        var dialog = new SaveFileDialog
        {
            Title = "Export engagement report",
            Filter = "HTML report (*.html)|*.html",
            FileName = "lotushat-report.html",
        };
        if (dialog.ShowDialog() == true)
        {
            File.WriteAllText(dialog.FileName, vm.BuildReportHtml());
        }
    }
}
