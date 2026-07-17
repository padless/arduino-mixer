using System.Diagnostics;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media.Imaging;
using System.Windows.Navigation;
using System.Windows.Threading;
using ArduinoMixer.Services;
using ArduinoMixer.ViewModels;

namespace ArduinoMixer;

public partial class MainWindow : Window
{
    private readonly MainViewModel _vm = new();
    private MixerController? _mixer;
    private int _pickerChannel = -1;
    private bool _committingSession;
    private bool _driverOfferScheduled;
    private DispatcherTimer? _driverProbeTimer;
    private object? _mutePressSender;
    private long _suppressMuteClicksUntilMs;

    public MainWindow()
    {
        InitializeComponent();
        ApplyWindowIcon();
        DataContext = _vm;
        SessionList.ItemsSource = _vm.SessionOptions;
        PresetPickerControl.PresetApplyRequested += OnPresetApply;
        PresetPickerControl.PresetDeleteRequested += OnPresetDelete;
        PresetSaveButtonControl.SaveNewRequested += OnSavePresetNew;
        PresetSaveButtonControl.OverwriteRequested += OnOverwritePreset;
    }

    private void ApplyWindowIcon()
    {
        try
        {
            var uri = new Uri("pack://application:,,,/Resources/ArduinoMixer.ico", UriKind.Absolute);
            var info = Application.GetResourceStream(uri);
            if (info?.Stream is null)
                return;
            using var stream = info.Stream;
            Icon = BitmapFrame.Create(stream, BitmapCreateOptions.None, BitmapCacheOption.OnLoad);
        }
        catch
        {
            // Window runs without custom title-bar icon; EXE icon still applies via ApplicationIcon.
        }
    }

    private void OnDeveloperLinkNavigate(object sender, RequestNavigateEventArgs e)
    {
        Process.Start(new ProcessStartInfo(e.Uri.AbsoluteUri) { UseShellExecute = true });
        e.Handled = true;
    }

    private void OnLoaded(object sender, RoutedEventArgs e)
    {
        _mixer = new MixerController(_vm, Dispatcher);
        _mixer.Start();
        if (_mixer.AudioInitError is not null)
        {
            MessageBox.Show(this,
                $"Failed to initialize Windows audio API (WASAPI).\n{_mixer.AudioInitError.Message}\n\n" +
                "The window will stay open; audio control may be unavailable.",
                "Arduino Mixer", MessageBoxButton.OK, MessageBoxImage.Warning);
        }

        _driverProbeTimer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(4) };
        _driverProbeTimer.Tick += OnDriverProbeTick;
        _driverProbeTimer.Start();
    }

    private void OnDriverProbeTick(object? sender, EventArgs e)
    {
        _driverProbeTimer?.Stop();
        if (_driverOfferScheduled)
            return;
        _driverOfferScheduled = true;
        if (_mixer?.Arduino.IsConnected == true)
            return;
        DriverInstaller.OfferIfDeviceMissing(this);
    }

    private void OnClosed(object? sender, EventArgs e)
    {
        _driverProbeTimer?.Stop();
        _mixer?.Dispose();
        _mixer = null;
    }

    private void OnMasterMuteDown(object sender, MouseButtonEventArgs e)
        => _mutePressSender = sender;

    private void OnMasterMuteClick(object sender, MouseButtonEventArgs e)
    {
        if (!TryAcceptMuteClick(sender))
            return;
        _mixer?.ToggleMasterMute();
    }

    private void OnMasterFaderDown(object sender, MouseButtonEventArgs e)
        => _vm.Master.IsDragging = true;

    private void OnMasterFaderUp(object sender, MouseButtonEventArgs e)
    {
        _vm.Master.IsDragging = false;
        _mixer?.FlushMasterVolumeToHardware();
        // Fader MouseUp can land on MUTE after capture release — ignore brief ghost clicks.
        _suppressMuteClicksUntilMs = Environment.TickCount64 + 280;
        _mutePressSender = null;
    }

    private void OnMasterVolumeChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
        => _mixer?.SetMasterVolumeFromUi(_vm.Master.Volume);

    private void OnChannelMuteDown(object sender, MouseButtonEventArgs e)
        => _mutePressSender = sender;

    private void OnChannelMuteClick(object sender, MouseButtonEventArgs e)
    {
        if (!TryAcceptMuteClick(sender))
            return;
        if (sender is FrameworkElement { DataContext: ChannelViewModel ch })
            _mixer?.ToggleChannelMute(ch);
    }

    private bool TryAcceptMuteClick(object sender)
    {
        var ok = ReferenceEquals(sender, _mutePressSender) &&
                 Environment.TickCount64 >= _suppressMuteClicksUntilMs;
        _mutePressSender = null;
        return ok;
    }

    private void OnChannelFaderDown(object sender, MouseButtonEventArgs e)
    {
        if (sender is FrameworkElement { DataContext: ChannelViewModel ch })
            ch.IsDragging = true;
    }

    private void OnChannelFaderUp(object sender, MouseButtonEventArgs e)
    {
        if (sender is FrameworkElement { DataContext: ChannelViewModel ch })
        {
            ch.IsDragging = false;
            _mixer?.FlushChannelVolumeToHardware(ch);
        }
        _suppressMuteClicksUntilMs = Environment.TickCount64 + 280;
        _mutePressSender = null;
    }

    private void OnChannelVolumeChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
    {
        if (sender is FrameworkElement { DataContext: ChannelViewModel ch })
            _mixer?.SetChannelVolumeFromUi(ch);
    }

    private void OnAssignClick(object sender, RoutedEventArgs e)
    {
        if (_mixer is null)
            return;

        int target;
        if (sender is FrameworkElement fe)
        {
            if (fe.DataContext is ChannelViewModel ch)
                target = ch.Index;
            else if (fe.Tag is int ti)
                target = ti;
            else if (fe.Tag is string ts && int.TryParse(ts, out var parsed))
                target = parsed;
            else
                target = MixerConstants.LogicalMaster;
        }
        else
        {
            target = MixerConstants.LogicalMaster;
        }

        _mixer.StartOrCancelAssign(target);
    }

    private void OnPickerClick(object sender, RoutedEventArgs e)
    {
        if (sender is not FrameworkElement { DataContext: ChannelViewModel ch } || _mixer is null)
            return;

        _mixer.RebuildSessionOptions();
        _pickerChannel = ch.Index;
        SessionPopup.PlacementTarget = (UIElement)sender;
        SessionPopup.IsOpen = true;
    }

    private void OnSessionActivate(object sender, MouseButtonEventArgs e) => CommitSessionSelection();

    private void OnSessionSelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_committingSession || !SessionPopup.IsOpen)
            return;
        if (SessionList.SelectedItem is not null)
            CommitSessionSelection();
    }

    private void OnSessionKeyDown(object sender, KeyEventArgs e)
    {
        if (e.Key == Key.Enter)
            CommitSessionSelection();
    }

    private void CommitSessionSelection()
    {
        if (_committingSession || _mixer is null)
            return;
        if (_pickerChannel < 0 || _pickerChannel >= _vm.Channels.Count)
            return;
        if (SessionList.SelectedItem is not SessionOptionViewModel opt)
            return;

        _committingSession = true;
        try
        {
            _mixer.BindSession(_pickerChannel, opt);
            SessionPopup.IsOpen = false;
            _pickerChannel = -1;
            SessionList.SelectedItem = null;
        }
        catch (Exception ex)
        {
            MessageBox.Show(this,
                $"Could not bind application:\n{ex.Message}",
                "Arduino Mixer",
                MessageBoxButton.OK,
                MessageBoxImage.Warning);
        }
        finally
        {
            _committingSession = false;
        }
    }

    private void OnSavePresetNew()
    {
        if (_mixer is null)
            return;
        var suggested = $"Пресет {_vm.Presets.Items.Count + 1}";
        var dlg = new NamePromptDialog("Сохранить пресет", suggested) { Owner = this };
        if (dlg.ShowDialog() == true && !string.IsNullOrWhiteSpace(dlg.ResultName))
            _mixer.SaveCurrentAsPreset(dlg.ResultName);
    }

    private void OnOverwritePreset()
        => _mixer?.OverwriteActivePreset();

    private void OnPresetApply(PresetItemViewModel item)
        => _mixer?.ApplyPreset(item.Id);

    private void OnPresetDelete(PresetItemViewModel item)
        => _mixer?.DeletePreset(item.Id);
}
