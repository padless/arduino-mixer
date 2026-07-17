using System.Windows;
using System.Windows.Media;

namespace ArduinoMixer.Controls;

public class SegmentedVuMeter : FrameworkElement
{
    public static readonly DependencyProperty LevelProperty =
        DependencyProperty.Register(nameof(Level), typeof(double), typeof(SegmentedVuMeter),
            new FrameworkPropertyMetadata(0.0, FrameworkPropertyMetadataOptions.AffectsRender));

    public static readonly DependencyProperty PeakProperty =
        DependencyProperty.Register(nameof(Peak), typeof(double), typeof(SegmentedVuMeter),
            new FrameworkPropertyMetadata(0.0, FrameworkPropertyMetadataOptions.AffectsRender));

    public static readonly DependencyProperty IsActiveProperty =
        DependencyProperty.Register(nameof(IsActive), typeof(bool), typeof(SegmentedVuMeter),
            new FrameworkPropertyMetadata(true, FrameworkPropertyMetadataOptions.AffectsRender));

    public static readonly DependencyProperty IsMasterProperty =
        DependencyProperty.Register(nameof(IsMaster), typeof(bool), typeof(SegmentedVuMeter),
            new FrameworkPropertyMetadata(false, FrameworkPropertyMetadataOptions.AffectsRender));

    public double Level
    {
        get => (double)GetValue(LevelProperty);
        set => SetValue(LevelProperty, value);
    }

    public double Peak
    {
        get => (double)GetValue(PeakProperty);
        set => SetValue(PeakProperty, value);
    }

    public bool IsActive
    {
        get => (bool)GetValue(IsActiveProperty);
        set => SetValue(IsActiveProperty, value);
    }

    public bool IsMaster
    {
        get => (bool)GetValue(IsMasterProperty);
        set => SetValue(IsMasterProperty, value);
    }

    private const int SegmentCount = 48;

    protected override void OnRender(DrawingContext dc)
    {
        var w = ActualWidth;
        var h = ActualHeight;
        if (w < 2 || h < 2)
            return;

        dc.DrawRoundedRectangle(new SolidColorBrush(Color.FromRgb(4, 5, 8)),
            new Pen(new SolidColorBrush(Color.FromRgb(10, 12, 16)), 1),
            new Rect(0, 0, w, h), 4, 4);
        dc.DrawRoundedRectangle(new SolidColorBrush(Color.FromRgb(3, 4, 7)), null,
            new Rect(2, 2, w - 4, h - 4), 3, 3);

        var host = new Rect(3, 3, w - 6, h - 6);
        var gap = 1.0;
        var segH = Math.Max(2, (host.Height - (SegmentCount - 1) * gap) / SegmentCount);
        var level = IsActive ? Math.Clamp(Level, 0, 1) : 0;
        var peak = IsActive ? Math.Clamp(Peak, 0, 1) : 0;
        var litCount = (int)Math.Round(level * SegmentCount);
        var peakIdx = (int)Math.Round(peak * SegmentCount);

        for (var i = 0; i < SegmentCount; i++)
        {
            var pos = SegmentCount > 1 ? 1.0 - (i / (double)(SegmentCount - 1)) : 0;
            var bottomIndex = SegmentCount - 1 - i;
            var lit = bottomIndex < litCount;
            var isPeak = peak > 0.02 && Math.Abs(bottomIndex - peakIdx) < 1;
            var y = host.Top + i * (segH + gap);
            Brush brush;
            if (isPeak)
                brush = Brushes.White;
            else if (lit)
                brush = new SolidColorBrush(SegColor(pos));
            else
                brush = new SolidColorBrush(Color.FromRgb(10, 12, 18));
            dc.DrawRoundedRectangle(brush, null, new Rect(host.Left, y, host.Width, segH), 1, 1);
        }
    }

    private Color SegColor(double pos)
    {
        if (pos >= 0.92) return Color.FromRgb(0xEF, 0x44, 0x44);
        if (pos >= 0.78) return Color.FromRgb(0xF9, 0x73, 0x16);
        if (pos >= 0.58) return Color.FromRgb(0xEA, 0xB3, 0x08);
        return IsMaster ? Color.FromRgb(0x55, 0xD9, 0x72) : Color.FromRgb(0x22, 0xC5, 0x5E);
    }
}
