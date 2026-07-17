using System.ComponentModel;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Animation;
using System.Windows.Threading;
using ArduinoMixer.ViewModels;

namespace ArduinoMixer.Controls;

public partial class PresetSaveButton : UserControl
{
    private static readonly Color AzureBg = Color.FromRgb(0x12, 0x16, 0x1E);
    private static readonly Color AzureBorder = Color.FromRgb(0x0E, 0x5F, 0x75);
    private static readonly Color AzureText = Color.FromRgb(0x00, 0xC8, 0xFF);
    private static readonly Color OrangeBg = Color.FromRgb(0x1A, 0x12, 0x08);
    private static readonly Color OrangeBorder = Color.FromRgb(0x9A, 0x34, 0x12);
    private static readonly Color OrangeText = Color.FromRgb(0xFF, 0xE8, 0xD4);
    private static readonly Color DisabledBg = Color.FromRgb(0x0A, 0x0C, 0x10);
    private static readonly Color DisabledBorder = Color.FromRgb(0x1A, 0x1E, 0x28);
    private static readonly Color DisabledText = Color.FromRgb(0x48, 0x4E, 0x5C);

    public event Action? SaveNewRequested;
    public event Action? OverwriteRequested;

    private PresetsViewModel? _vm;
    private bool _confirming;

    public PresetSaveButton()
    {
        InitializeComponent();
        DataContextChanged += OnDataContextChanged;
        Loaded += (_, _) => SyncEnabledChrome(animate: false);
        Unloaded += (_, _) => DetachVm();
    }

    private PresetsViewModel? Vm => _vm ?? DataContext as PresetsViewModel;

    private void OnDataContextChanged(object sender, DependencyPropertyChangedEventArgs e)
    {
        DetachVm();
        _vm = e.NewValue as PresetsViewModel;
        if (_vm is not null)
        {
            _vm.PropertyChanged += OnVmPropertyChanged;
            SyncEnabledChrome(animate: false);
        }
    }

    private void DetachVm()
    {
        if (_vm is null)
            return;
        _vm.PropertyChanged -= OnVmPropertyChanged;
        _vm = null;
    }

    private void OnVmPropertyChanged(object? sender, PropertyChangedEventArgs e)
    {
        if (e.PropertyName is not (nameof(PresetsViewModel.IsDirty)
            or nameof(PresetsViewModel.HasSelection)
            or nameof(PresetsViewModel.IsCleanSelection)
            or nameof(PresetsViewModel.CanSavePreset)))
            return;

        if (Vm is not { CanSavePreset: true })
            CancelConfirm(animated: false);

        SyncEnabledChrome(animate: true);
    }

    private void SyncEnabledChrome(bool animate)
    {
        if (_confirming)
            return;

        var enabled = Vm?.CanSavePreset == true;
        IsEnabled = enabled;
        Host.Cursor = enabled ? Cursors.Hand : Cursors.Arrow;
        Host.IsHitTestVisible = enabled;

        if (!enabled)
        {
            ApplyChrome(DisabledBg, DisabledBorder, DisabledText, animate);
            return;
        }

        ApplyChrome(AzureBg, AzureBorder, AzureText, animate);
    }

    private void OnHostClick(object sender, MouseButtonEventArgs e)
    {
        if (_confirming || Vm is not { CanSavePreset: true })
            return;

        if (Vm.IsDirty)
        {
            BeginConfirm();
            return;
        }

        SaveNewRequested?.Invoke();
    }

    private void OnYesClick(object sender, RoutedEventArgs e)
    {
        e.Handled = true;
        CancelConfirm(animated: false);
        OverwriteRequested?.Invoke();
    }

    private void OnNoClick(object sender, RoutedEventArgs e)
    {
        e.Handled = true;
        CancelConfirm(animated: true);
        SaveNewRequested?.Invoke();
    }

    private void BeginConfirm()
    {
        _confirming = true;
        ConfirmPanel.Visibility = Visibility.Visible;
        IdleLabel.Visibility = Visibility.Collapsed;

        ConfirmLabel.Opacity = 0;
        YesBtn.Opacity = 0;
        NoBtn.Opacity = 0;
        YesShift.BeginAnimation(TranslateTransform.XProperty, null);
        NoShift.BeginAnimation(TranslateTransform.XProperty, null);
        YesShift.X = -40;
        NoShift.X = 40;

        ApplyChrome(OrangeBg, OrangeBorder, OrangeText, animate: true);

        Dispatcher.BeginInvoke(() =>
        {
            var ease = new CubicEase { EasingMode = EasingMode.EaseOut };
            var slide = TimeSpan.FromMilliseconds(260);

            YesBtn.BeginAnimation(OpacityProperty,
                new DoubleAnimation(0, 1, slide) { EasingFunction = ease });
            NoBtn.BeginAnimation(OpacityProperty,
                new DoubleAnimation(0, 1, slide) { EasingFunction = ease });
            ConfirmLabel.BeginAnimation(OpacityProperty,
                new DoubleAnimation(0, 1, TimeSpan.FromMilliseconds(220))
                {
                    BeginTime = TimeSpan.FromMilliseconds(60),
                    EasingFunction = ease
                });

            YesShift.BeginAnimation(TranslateTransform.XProperty,
                new DoubleAnimation(-40, 0, slide) { EasingFunction = ease });
            NoShift.BeginAnimation(TranslateTransform.XProperty,
                new DoubleAnimation(40, 0, slide) { EasingFunction = ease });
        }, DispatcherPriority.Loaded);
    }

    private void CancelConfirm(bool animated)
    {
        if (!_confirming && ConfirmPanel.Visibility != Visibility.Visible)
        {
            IdleLabel.Visibility = Visibility.Visible;
            SyncEnabledChrome(animate: false);
            return;
        }

        if (!animated)
        {
            StopConfirmAnims();
            ConfirmPanel.Visibility = Visibility.Collapsed;
            IdleLabel.Visibility = Visibility.Visible;
            IdleLabel.Text = "Сохранить пресет";
            _confirming = false;
            SyncEnabledChrome(animate: false);
            return;
        }

        var ease = new CubicEase { EasingMode = EasingMode.EaseIn };
        var slide = TimeSpan.FromMilliseconds(220);

        YesShift.BeginAnimation(TranslateTransform.XProperty,
            new DoubleAnimation(YesShift.X, -40, slide) { EasingFunction = ease });
        NoShift.BeginAnimation(TranslateTransform.XProperty,
            new DoubleAnimation(NoShift.X, 40, slide) { EasingFunction = ease });

        var fade = new DoubleAnimation(1, 0, TimeSpan.FromMilliseconds(180)) { EasingFunction = ease };
        YesBtn.BeginAnimation(OpacityProperty, fade);
        NoBtn.BeginAnimation(OpacityProperty, fade);
        ConfirmLabel.BeginAnimation(OpacityProperty, fade);

        fade.Completed += (_, _) =>
        {
            ConfirmPanel.Visibility = Visibility.Collapsed;
            IdleLabel.Visibility = Visibility.Visible;
            IdleLabel.Text = "Сохранить пресет";
            _confirming = false;
            SyncEnabledChrome(animate: true);
        };
    }

    private void ApplyChrome(Color bg, Color border, Color text, bool animate)
    {
        AnimateBrush(HostBackground, bg, animate);
        AnimateBrush(HostBorder, border, animate);

        if (IdleLabel.Foreground is not SolidColorBrush textBrush)
        {
            textBrush = new SolidColorBrush(text);
            IdleLabel.Foreground = textBrush;
        }

        AnimateBrush(textBrush, text, animate);
    }

    private static void AnimateBrush(SolidColorBrush brush, Color to, bool animate)
    {
        var from = brush.Color;
        brush.BeginAnimation(SolidColorBrush.ColorProperty, null);
        brush.Color = from;

        if (!animate || from == to)
        {
            brush.Color = to;
            return;
        }

        brush.BeginAnimation(SolidColorBrush.ColorProperty,
            new ColorAnimation(from, to, TimeSpan.FromMilliseconds(240))
            {
                EasingFunction = new CubicEase { EasingMode = EasingMode.EaseInOut },
                FillBehavior = FillBehavior.HoldEnd
            });
    }

    private void StopConfirmAnims()
    {
        YesBtn.BeginAnimation(OpacityProperty, null);
        NoBtn.BeginAnimation(OpacityProperty, null);
        ConfirmLabel.BeginAnimation(OpacityProperty, null);
        YesShift.BeginAnimation(TranslateTransform.XProperty, null);
        NoShift.BeginAnimation(TranslateTransform.XProperty, null);
        YesShift.X = -40;
        NoShift.X = 40;
        YesBtn.Opacity = 0;
        NoBtn.Opacity = 0;
        ConfirmLabel.Opacity = 0;
    }
}
