using System.Windows;
using System.Windows.Threading;

namespace ArduinoMixer;

public partial class App : Application
{
    protected override void OnStartup(StartupEventArgs e)
    {
        base.OnStartup(e);

        DispatcherUnhandledException += (_, args) =>
        {
            MessageBox.Show(
                $"Unexpected error:\n{args.Exception.Message}",
                "Arduino Mixer",
                MessageBoxButton.OK,
                MessageBoxImage.Error);
            args.Handled = true;
        };

        AppDomain.CurrentDomain.UnhandledException += (_, args) =>
        {
            if (args.ExceptionObject is Exception ex)
            {
                MessageBox.Show(
                    $"Fatal error:\n{ex.Message}",
                    "Arduino Mixer",
                    MessageBoxButton.OK,
                    MessageBoxImage.Error);
            }
        };
    }
}
