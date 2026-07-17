using System.Windows;
using System.Windows.Media;

namespace ArduinoMixer.Controls;

public class LedLamp : FrameworkElement
{
    public static readonly DependencyProperty LedStateProperty =
        DependencyProperty.Register(nameof(LedState), typeof(int), typeof(LedLamp),
            new FrameworkPropertyMetadata(0, FrameworkPropertyMetadataOptions.AffectsRender));

    public static readonly DependencyProperty LampSizeProperty =
        DependencyProperty.Register(nameof(LampSize), typeof(double), typeof(LedLamp),
            new FrameworkPropertyMetadata(9.0, FrameworkPropertyMetadataOptions.AffectsMeasure | FrameworkPropertyMetadataOptions.AffectsRender));

    public int LedState
    {
        get => (int)GetValue(LedStateProperty);
        set => SetValue(LedStateProperty, value);
    }

    public double LampSize
    {
        get => (double)GetValue(LampSizeProperty);
        set => SetValue(LampSizeProperty, value);
    }

    protected override Size MeasureOverride(Size availableSize)
    {
        var s = LampSize + 8;
        return new Size(s, s);
    }

    protected override void OnRender(DrawingContext dc)
    {
        var color = LedColor(LedState);
        var cx = ActualWidth / 2;
        var cy = ActualHeight / 2;
        var coreR = LampSize / 2;

        if (LedState != 0)
        {
            dc.DrawEllipse(new SolidColorBrush(Color.FromArgb(46, color.R, color.G, color.B)), null,
                new Point(cx, cy), coreR + 5, coreR + 5);
        }

        var glow = LedState == 0 ? 0.25 : 1.0;
        var hi = Color.FromRgb(
            (byte)Math.Min(255, color.R * 1.35),
            (byte)Math.Min(255, color.G * 1.35),
            (byte)Math.Min(255, color.B * 1.35));
        var lo = Color.FromRgb(
            (byte)(color.R / 1.15),
            (byte)(color.G / 1.15),
            (byte)(color.B / 1.15));

        var brush = new LinearGradientBrush(hi, lo, 90);
        brush.Opacity = glow;
        dc.DrawEllipse(brush, null, new Point(cx, cy), coreR, coreR);
    }

    private static Color LedColor(int state) => state switch
    {
        1 => Color.FromRgb(0xF9, 0x73, 0x16),
        2 => Color.FromRgb(0x22, 0xC5, 0x5E),
        3 => Color.FromRgb(0xB4, 0x20, 0x26),
        4 => Color.FromRgb(0x00, 0xC8, 0xFF),
        5 => Color.FromRgb(0x32, 0x12, 0x12),
        6 => Color.FromRgb(0x8B, 0x5C, 0xF6),
        7 => Color.FromRgb(0x50, 0xA0, 0xFF),
        _ => Color.FromRgb(0x28, 0x2C, 0x36),
    };
}
