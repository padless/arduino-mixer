using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Shapes;

namespace ArduinoMixer.Controls;

public partial class ConsoleFader : UserControl
{
    public static readonly DependencyProperty VolumeProperty =
        DependencyProperty.Register(nameof(Volume), typeof(double), typeof(ConsoleFader),
            new FrameworkPropertyMetadata(0.75, FrameworkPropertyMetadataOptions.BindsTwoWayByDefault, OnVolumeChanged));

    public static readonly DependencyProperty IsMasterProperty =
        DependencyProperty.Register(nameof(IsMaster), typeof(bool), typeof(ConsoleFader),
            new PropertyMetadata(false, OnStyleChanged));

    public static readonly DependencyProperty FaderEnabledProperty =
        DependencyProperty.Register(nameof(FaderEnabled), typeof(bool), typeof(ConsoleFader),
            new PropertyMetadata(true, OnStyleChanged));

    public double Volume
    {
        get => (double)GetValue(VolumeProperty);
        set => SetValue(VolumeProperty, value);
    }

    public bool IsMaster
    {
        get => (bool)GetValue(IsMasterProperty);
        set => SetValue(IsMasterProperty, value);
    }

    public bool FaderEnabled
    {
        get => (bool)GetValue(FaderEnabledProperty);
        set => SetValue(FaderEnabledProperty, value);
    }

    public event RoutedPropertyChangedEventHandler<double>? VolumeChanged;
    public event MouseButtonEventHandler? DragStarted;
    public event MouseButtonEventHandler? DragEnded;

    private bool _dragging;
    private bool _smoothing;
    private double _visualVolume = 0.75;
    private double _animTarget = 0.75;
    private double _lastRenderMs;

    /// <summary>Hardware quantize step from Settings (percent). Used for anti-chatter hysteresis.</summary>
    public static int RemoteStepPercent { get; set; } = 1;

    private double StepEpsilon => Math.Max(0.012, (RemoteStepPercent / 100.0) + 0.001);

    public ConsoleFader()
    {
        InitializeComponent();
        SizeChanged += (_, _) =>
        {
            DrawTicks();
            UpdateCapVisual();
        };
        Loaded += (_, _) =>
        {
            _visualVolume = _animTarget = Math.Clamp(Volume, 0, 1);
            ApplyStyle();
            DrawTicks();
            UpdateCapVisual();
        };
        Unloaded += (_, _) => StopSmoothing();
    }

    private static void OnVolumeChanged(DependencyObject d, DependencyPropertyChangedEventArgs e)
    {
        if (d is not ConsoleFader f)
            return;

        var incoming = Math.Clamp((double)e.NewValue, 0, 1);
        if (f._dragging)
        {
            f._visualVolume = f._animTarget = incoming;
            f.UpdateCapVisual();
            return;
        }

        // Drop single-step reverse flicker while still catching up (removes "тряска").
        var toIncoming = incoming - f._visualVolume;
        var toCurrentTarget = f._animTarget - f._visualVolume;
        if (Math.Abs(incoming - f._animTarget) <= f.StepEpsilon &&
            Math.Abs(toCurrentTarget) > 0.004 &&
            Math.Sign(toIncoming) != 0 &&
            Math.Sign(toCurrentTarget) != 0 &&
            Math.Sign(toIncoming) != Math.Sign(toCurrentTarget))
        {
            return;
        }

        f._animTarget = incoming;
        f.StartSmoothing();
    }

    private static void OnStyleChanged(DependencyObject d, DependencyPropertyChangedEventArgs e)
    {
        if (d is ConsoleFader f)
            f.ApplyStyle();
    }

    private void StartSmoothing()
    {
        if (_smoothing)
            return;
        _smoothing = true;
        _lastRenderMs = 0;
        CompositionTarget.Rendering += OnRendering;
    }

    private void StopSmoothing()
    {
        if (!_smoothing)
            return;
        _smoothing = false;
        CompositionTarget.Rendering -= OnRendering;
    }

    private void OnRendering(object? sender, EventArgs e)
    {
        var now = Environment.TickCount64;
        var dt = _lastRenderMs <= 0 ? 1.0 / 60.0 : Math.Clamp((now - _lastRenderMs) / 1000.0, 0.001, 0.05);
        _lastRenderMs = now;

        var target = _animTarget;
        var dist = Math.Abs(target - _visualVolume);

        // Always ease — never teleport. Larger gaps catch up a bit faster but still glide.
        // Aim ~180ms for a full 0→1 sweep, slower for tiny 2% steps.
        var hz = dist < 0.03 ? 14.0 : Math.Clamp(4.2 / Math.Max(dist, 0.04), 9.0, 16.0);
        var alpha = 1.0 - Math.Exp(-hz * dt);
        _visualVolume += (target - _visualVolume) * alpha;

        if (Math.Abs(target - _visualVolume) < 0.001)
        {
            _visualVolume = target;
            UpdateCapVisual();
            StopSmoothing();
            return;
        }

        UpdateCapVisual();
    }

    private void ApplyStyle()
    {
        if (CapFill is null)
            return;
        var cap = IsMaster ? Color.FromRgb(0x8B, 0x5C, 0xF6) : Color.FromRgb(0x00, 0xC8, 0xFF);
        var hi = IsMaster ? Color.FromRgb(0xC8, 0xAA, 0xFF) : Color.FromRgb(0x78, 0xE6, 0xFF);
        CapFill.GradientStops[0].Color = Lighten(hi, 1.08);
        CapFill.GradientStops[1].Color = cap;
        CapFill.GradientStops[2].Color = Darken(cap, 1.25);
        Cap.Visibility = FaderEnabled ? Visibility.Visible : Visibility.Collapsed;
        DisabledMark.Visibility = FaderEnabled ? Visibility.Collapsed : Visibility.Visible;
        UpdateCapVisual();
    }

    private void DrawTicks()
    {
        if (TickHost.ActualHeight <= 0)
            return;
        TickHost.Children.Clear();
        var h = TickHost.ActualHeight;
        var w = TickHost.ActualWidth;
        double[] marks = [0, 0.25, 0.5, 0.75, 1.0];
        foreach (var m in marks)
        {
            var y = m * h;
            TickHost.Children.Add(new Line
            {
                X1 = 0,
                X2 = w,
                Y1 = y,
                Y2 = y,
                Stroke = new SolidColorBrush(Color.FromRgb(0x1A, 0x1E, 0x28)),
                StrokeThickness = 1
            });
        }
    }

    private void UpdateCapVisual()
    {
        if (Track.ActualHeight <= 0 || Cap is null)
            return;
        var range = Track.ActualHeight - Cap.Height - 6;
        if (range <= 0)
            return;
        var v = Math.Clamp(_visualVolume, 0, 1);
        Canvas.SetTop(Cap, 3 + (1.0 - v) * range);
        Canvas.SetLeft(Cap, 3);
        Cap.Width = Math.Max(10, Track.ActualWidth - 6);
    }

    private void Track_MouseDown(object sender, MouseButtonEventArgs e)
    {
        if (!FaderEnabled)
            return;
        StopSmoothing();
        _dragging = true;
        Track.CaptureMouse();
        e.Handled = true;
        DragStarted?.Invoke(this, e);
        SetFromY(e.GetPosition(Track).Y);
    }

    private void Track_MouseMove(object sender, MouseEventArgs e)
    {
        if (!_dragging)
            return;
        SetFromY(e.GetPosition(Track).Y);
    }

    private void Track_MouseUp(object sender, MouseButtonEventArgs e)
    {
        if (!_dragging)
            return;
        _dragging = false;
        Track.ReleaseMouseCapture();
        e.Handled = true;
        DragEnded?.Invoke(this, e);
    }

    private void SetFromY(double y)
    {
        var range = Track.ActualHeight - Cap.Height - 6;
        if (range <= 0)
            return;
        var rel = 1.0 - ((y - 3) / range);
        rel = Math.Clamp(rel, 0, 1);
        var old = Volume;
        _visualVolume = _animTarget = rel;
        Volume = rel;
        VolumeChanged?.Invoke(this, new RoutedPropertyChangedEventArgs<double>(old, rel));
        UpdateCapVisual();
    }

    private static Color Lighten(Color c, double factor) => Color.FromRgb(
        (byte)Math.Min(255, c.R * factor),
        (byte)Math.Min(255, c.G * factor),
        (byte)Math.Min(255, c.B * factor));

    private static Color Darken(Color c, double factor) => Color.FromRgb(
        (byte)(c.R / factor),
        (byte)(c.G / factor),
        (byte)(c.B / factor));
}
