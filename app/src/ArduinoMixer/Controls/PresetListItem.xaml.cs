using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Animation;
using System.Windows.Threading;
using ArduinoMixer.ViewModels;

namespace ArduinoMixer.Controls;

public partial class PresetListItem : UserControl
{
    public event Action<PresetItemViewModel>? ApplyRequested;
    public event Action<PresetItemViewModel>? DeleteConfirmed;

    private readonly TranslateTransform _nameShift = new();
    private readonly DispatcherTimer _marqueeDelay = new() { Interval = TimeSpan.FromMilliseconds(420) };
    private readonly DispatcherTimer _marqueeLoopPause = new() { Interval = TimeSpan.FromMilliseconds(1500) };
    private bool _marqueeArmed;
    private DoubleAnimation? _marqueeAnim;

    public PresetListItem()
    {
        InitializeComponent();
        NameText.RenderTransform = _nameShift;
        _marqueeDelay.Tick += (_, _) =>
        {
            _marqueeDelay.Stop();
            StartMarquee();
        };
        _marqueeLoopPause.Tick += (_, _) =>
        {
            _marqueeLoopPause.Stop();
            if (!_marqueeArmed)
                return;
            _nameShift.BeginAnimation(TranslateTransform.XProperty, null);
            _nameShift.X = 0;
            StartMarquee();
        };
        Loaded += (_, _) => LayoutName();
        SizeChanged += (_, _) => LayoutName();
    }

    private PresetItemViewModel? Vm => DataContext as PresetItemViewModel;

    private void LayoutName()
    {
        NameText.Measure(new Size(double.PositiveInfinity, double.PositiveInfinity));
        NameCanvas.Height = Math.Max(18, NameText.DesiredSize.Height);
        if (!_marqueeArmed)
            _nameShift.X = 0;
    }

    private void OnNameMouseEnter(object sender, MouseEventArgs e)
    {
        if (Vm is null || Vm.IsConfirming || Vm.IsRemoving)
            return;
        _marqueeArmed = true;
        _marqueeDelay.Stop();
        _marqueeLoopPause.Stop();
        _marqueeDelay.Start();
    }

    private void OnNameMouseLeave(object sender, MouseEventArgs e)
    {
        _marqueeDelay.Stop();
        _marqueeLoopPause.Stop();
        _marqueeArmed = false;
        StopMarquee(reset: true);
    }

    private void StartMarquee()
    {
        if (!_marqueeArmed || Vm is null || Vm.IsConfirming || Vm.IsRemoving)
            return;

        NameText.Measure(new Size(double.PositiveInfinity, double.PositiveInfinity));
        var textW = NameText.DesiredSize.Width;
        var clipW = NameClip.ActualWidth;
        var overflow = textW - clipW;
        if (overflow <= 2)
            return;

        _nameShift.BeginAnimation(TranslateTransform.XProperty, null);
        _nameShift.X = 0;

        var seconds = Math.Clamp(overflow / 38.0, 1.2, 8.0);
        _marqueeAnim = new DoubleAnimation(0, -overflow, TimeSpan.FromSeconds(seconds))
        {
            BeginTime = TimeSpan.FromMilliseconds(80),
            EasingFunction = new CubicEase { EasingMode = EasingMode.EaseInOut },
            FillBehavior = FillBehavior.HoldEnd
        };
        _marqueeAnim.Completed += OnMarqueePassCompleted;
        _nameShift.BeginAnimation(TranslateTransform.XProperty, _marqueeAnim);
    }

    private void OnMarqueePassCompleted(object? sender, EventArgs e)
    {
        if (_marqueeAnim is not null)
            _marqueeAnim.Completed -= OnMarqueePassCompleted;
        if (!_marqueeArmed)
            return;
        _marqueeLoopPause.Stop();
        _marqueeLoopPause.Start();
    }

    private void StopMarquee(bool reset)
    {
        if (_marqueeAnim is not null)
        {
            _marqueeAnim.Completed -= OnMarqueePassCompleted;
            _marqueeAnim = null;
        }
        _marqueeLoopPause.Stop();
        _nameShift.BeginAnimation(TranslateTransform.XProperty, null);
        if (!reset)
            return;

        var from = _nameShift.X;
        if (Math.Abs(from) < 0.5)
        {
            _nameShift.X = 0;
            return;
        }

        var back = new DoubleAnimation(from, 0, TimeSpan.FromMilliseconds(180))
        {
            EasingFunction = new CubicEase { EasingMode = EasingMode.EaseOut }
        };
        _nameShift.BeginAnimation(TranslateTransform.XProperty, back);
    }

    private void OnRowClick(object sender, MouseButtonEventArgs e)
    {
        if (Vm is null || Vm.IsConfirming || Vm.IsRemoving)
            return;
        ApplyRequested?.Invoke(Vm);
    }

    private void OnTrashClick(object sender, RoutedEventArgs e)
    {
        e.Handled = true;
        if (Vm is null || Vm.IsRemoving)
            return;
        _marqueeDelay.Stop();
        StopMarquee(reset: true);
        BeginConfirm();
    }

    private void OnYesClick(object sender, RoutedEventArgs e)
    {
        e.Handled = true;
        if (Vm is null)
            return;
        BeginRemove();
    }

    private void OnNoClick(object sender, RoutedEventArgs e)
    {
        e.Handled = true;
        if (Vm is null)
            return;
        CancelConfirm();
    }

    public void ResetConfirmState()
    {
        if (Vm is { IsRemoving: true })
            return;

        _marqueeDelay.Stop();
        _marqueeLoopPause.Stop();
        _marqueeArmed = false;
        StopMarquee(reset: false);
        _nameShift.X = 0;

        ConfirmFill.BeginAnimation(WidthProperty, null);
        ConfirmFill.Width = 0;
        ConfirmFill.Opacity = 1;
        ConfirmPanel.BeginAnimation(OpacityProperty, null);
        ConfirmPanel.Opacity = 1;
        ConfirmPanel.Visibility = Visibility.Collapsed;
        ConfirmLabel.BeginAnimation(OpacityProperty, null);
        YesBtn.BeginAnimation(OpacityProperty, null);
        NoBtn.BeginAnimation(OpacityProperty, null);
        ConfirmLabel.Opacity = 0;
        YesBtn.Opacity = 0;
        NoBtn.Opacity = 0;
        RowContent.BeginAnimation(OpacityProperty, null);
        RowContent.Opacity = 1;

        if (Vm is not null)
            Vm.IsConfirming = false;
    }

    private void BeginConfirm()
    {
        if (Vm is null)
            return;
        Vm.IsConfirming = true;
        ConfirmPanel.Visibility = Visibility.Visible;
        ConfirmLabel.Opacity = 0;
        YesBtn.Opacity = 0;
        NoBtn.Opacity = 0;
        ConfirmFill.BeginAnimation(WidthProperty, null);
        ConfirmFill.Width = 0;
        ConfirmFill.Opacity = 1;
        ConfirmPanel.Opacity = 1;

        Dispatcher.BeginInvoke(() =>
        {
            var w = Math.Max(ActualWidth, 200);
            var anim = new DoubleAnimation(0, w, TimeSpan.FromMilliseconds(300))
            {
                EasingFunction = new CubicEase { EasingMode = EasingMode.EaseOut }
            };
            ConfirmFill.BeginAnimation(WidthProperty, anim);

            var fadeIn = new DoubleAnimation(0, 1, TimeSpan.FromMilliseconds(240))
            {
                BeginTime = TimeSpan.FromMilliseconds(100),
                EasingFunction = new CubicEase { EasingMode = EasingMode.EaseOut }
            };
            ConfirmLabel.BeginAnimation(OpacityProperty, fadeIn);
            YesBtn.BeginAnimation(OpacityProperty, fadeIn);
            NoBtn.BeginAnimation(OpacityProperty, fadeIn);
        }, DispatcherPriority.Loaded);
    }

    private void CancelConfirm()
    {
        if (Vm is null)
            return;

        var current = ConfirmFill.RenderSize.Width;
        if (current <= 0)
            current = ConfirmFill.Width;
        if (double.IsNaN(current) || current <= 0)
            current = ActualWidth;

        ConfirmFill.BeginAnimation(WidthProperty, null);
        ConfirmFill.Width = current;

        var anim = new DoubleAnimation(current, 0, TimeSpan.FromMilliseconds(280))
        {
            EasingFunction = new CubicEase { EasingMode = EasingMode.EaseIn }
        };
        anim.Completed += (_, _) =>
        {
            ConfirmPanel.Visibility = Visibility.Collapsed;
            ConfirmFill.BeginAnimation(WidthProperty, null);
            ConfirmFill.Width = 0;
            if (Vm is not null)
                Vm.IsConfirming = false;
        };
        ConfirmFill.BeginAnimation(WidthProperty, anim);

        var fadeOut = new DoubleAnimation(1, 0, TimeSpan.FromMilliseconds(180))
        {
            EasingFunction = new CubicEase { EasingMode = EasingMode.EaseIn }
        };
        ConfirmLabel.BeginAnimation(OpacityProperty, fadeOut);
        YesBtn.BeginAnimation(OpacityProperty, fadeOut);
        NoBtn.BeginAnimation(OpacityProperty, fadeOut);
    }

    private void BeginRemove()
    {
        if (Vm is null)
            return;
        Vm.IsRemoving = true;
        IsHitTestVisible = false;
        _marqueeDelay.Stop();
        StopMarquee(reset: false);

        ConfirmFill.BeginAnimation(WidthProperty, null);
        if (ConfirmFill.ActualWidth > 0)
            ConfirmFill.Width = ConfirmFill.ActualWidth;

        // Animate Height — ScaleY LayoutTransform often fails to reflow ItemsControl smoothly
        var startH = Math.Max(RowHost.ActualHeight, 42);
        RowHost.BeginAnimation(HeightProperty, null);
        RowHost.Height = startH;

        var sb = new Storyboard();
        Timeline.SetDesiredFrameRate(sb, 60);

        var redFade = new DoubleAnimation(1, 0, TimeSpan.FromMilliseconds(360))
        {
            EasingFunction = new CubicEase { EasingMode = EasingMode.EaseOut }
        };
        Storyboard.SetTarget(redFade, ConfirmFill);
        Storyboard.SetTargetProperty(redFade, new PropertyPath(OpacityProperty));

        var panelFade = new DoubleAnimation(1, 0, TimeSpan.FromMilliseconds(320))
        {
            EasingFunction = new CubicEase { EasingMode = EasingMode.EaseOut }
        };
        Storyboard.SetTarget(panelFade, ConfirmPanel);
        Storyboard.SetTargetProperty(panelFade, new PropertyPath(OpacityProperty));

        var contentFade = new DoubleAnimation(1, 0, TimeSpan.FromMilliseconds(280))
        {
            EasingFunction = new CubicEase { EasingMode = EasingMode.EaseOut }
        };
        Storyboard.SetTarget(contentFade, RowContent);
        Storyboard.SetTargetProperty(contentFade, new PropertyPath(OpacityProperty));

        var collapse = new DoubleAnimation(startH, 0, TimeSpan.FromMilliseconds(480))
        {
            BeginTime = TimeSpan.FromMilliseconds(60),
            EasingFunction = new CubicEase { EasingMode = EasingMode.EaseInOut }
        };
        Storyboard.SetTarget(collapse, RowHost);
        Storyboard.SetTargetProperty(collapse, new PropertyPath(HeightProperty));

        var hostFade = new DoubleAnimation(1, 0, TimeSpan.FromMilliseconds(420))
        {
            BeginTime = TimeSpan.FromMilliseconds(80),
            EasingFunction = new CubicEase { EasingMode = EasingMode.EaseOut }
        };
        Storyboard.SetTarget(hostFade, this);
        Storyboard.SetTargetProperty(hostFade, new PropertyPath(OpacityProperty));

        sb.Children.Add(redFade);
        sb.Children.Add(panelFade);
        sb.Children.Add(contentFade);
        sb.Children.Add(collapse);
        sb.Children.Add(hostFade);

        sb.Completed += (_, _) =>
        {
            if (Vm is not null)
                DeleteConfirmed?.Invoke(Vm);
        };
        sb.Begin(this, isControllable: true);
    }
}
