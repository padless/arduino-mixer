using System.Globalization;
using System.Windows;
using System.Windows.Data;
using System.Windows.Media;

namespace ArduinoMixer.Converters;

public sealed class BoolToVisibilityConverter : IValueConverter
{
    public object Convert(object value, Type targetType, object parameter, CultureInfo culture)
        => value is true ? Visibility.Visible : Visibility.Collapsed;

    public object ConvertBack(object value, Type targetType, object parameter, CultureInfo culture)
        => value is Visibility.Visible;
}

public sealed class InverseBoolToVisConverter : IValueConverter
{
    public object Convert(object value, Type targetType, object parameter, CultureInfo culture)
        => value is true ? Visibility.Collapsed : Visibility.Visible;

    public object ConvertBack(object value, Type targetType, object parameter, CultureInfo culture)
        => value is Visibility.Collapsed;
}

public sealed class BoundTextBrushConverter : IValueConverter
{
    public object Convert(object value, Type targetType, object parameter, CultureInfo culture)
        => new SolidColorBrush(value is true
            ? Color.FromRgb(0xE8, 0xEB, 0xF2)
            : Color.FromRgb(0x6C, 0x74, 0x84));

    public object ConvertBack(object value, Type targetType, object parameter, CultureInfo culture)
        => Binding.DoNothing;
}

public sealed class SimpleMuteBgConverter : IValueConverter
{
    public object Convert(object value, Type targetType, object parameter, CultureInfo culture)
        => new SolidColorBrush(value is true
            ? Color.FromRgb(0xB4, 0x20, 0x26)
            : Color.FromRgb(0x0E, 0x10, 0x16));

    public object ConvertBack(object value, Type targetType, object parameter, CultureInfo culture)
        => Binding.DoNothing;
}

public sealed class SimpleMuteBorderConverter : IValueConverter
{
    public object Convert(object value, Type targetType, object parameter, CultureInfo culture)
        => new SolidColorBrush(value is true
            ? Color.FromRgb(0xFF, 0x60, 0x60)
            : Color.FromRgb(0x24, 0x2A, 0x36));

    public object ConvertBack(object value, Type targetType, object parameter, CultureInfo culture)
        => Binding.DoNothing;
}

public sealed class SimpleMuteTextConverter : IValueConverter
{
    public object Convert(object value, Type targetType, object parameter, CultureInfo culture)
        => new SolidColorBrush(value is true
            ? Color.FromRgb(0xFF, 0xE6, 0xE6)
            : Color.FromRgb(0x6C, 0x74, 0x84));

    public object ConvertBack(object value, Type targetType, object parameter, CultureInfo culture)
        => Binding.DoNothing;
}

public sealed class MuteRowBackgroundConverter : IMultiValueConverter
{
    public object Convert(object[] values, Type targetType, object parameter, CultureInfo culture)
    {
        var monitoring = values.Length > 0 && values[0] is true;
        var dim = values.Length > 1 && values[1] is true;
        var muted = values.Length > 2 && values[2] is true;
        if (monitoring) return new SolidColorBrush(Color.FromRgb(0x14, 0x20, 0x30));
        if (dim) return new SolidColorBrush(Color.FromRgb(0x28, 0x18, 0x18));
        if (muted) return new SolidColorBrush(Color.FromRgb(0xB4, 0x20, 0x26));
        return new SolidColorBrush(Color.FromRgb(0x0E, 0x10, 0x16));
    }

    public object[] ConvertBack(object value, Type[] targetTypes, object parameter, CultureInfo culture)
        => throw new NotSupportedException();
}

public sealed class MuteRowBorderConverter : IMultiValueConverter
{
    public object Convert(object[] values, Type targetType, object parameter, CultureInfo culture)
    {
        var monitoring = values.Length > 0 && values[0] is true;
        var dim = values.Length > 1 && values[1] is true;
        var muted = values.Length > 2 && values[2] is true;
        if (monitoring) return new SolidColorBrush(Color.FromRgb(0x00, 0xC8, 0xFF));
        if (dim) return new SolidColorBrush(Color.FromRgb(0x70, 0x30, 0x30));
        if (muted) return new SolidColorBrush(Color.FromRgb(0xFF, 0x60, 0x60));
        return new SolidColorBrush(Color.FromRgb(0x24, 0x2A, 0x36));
    }

    public object[] ConvertBack(object value, Type[] targetTypes, object parameter, CultureInfo culture)
        => throw new NotSupportedException();
}

public sealed class MuteRowTextConverter : IMultiValueConverter
{
    public object Convert(object[] values, Type targetType, object parameter, CultureInfo culture)
    {
        var monitoring = values.Length > 0 && values[0] is true;
        var dim = values.Length > 1 && values[1] is true;
        var muted = values.Length > 2 && values[2] is true;
        if (monitoring) return new SolidColorBrush(Color.FromRgb(0x00, 0xC8, 0xFF));
        if (dim) return new SolidColorBrush(Color.FromRgb(0xFF, 0xB0, 0xB0));
        if (muted) return new SolidColorBrush(Color.FromRgb(0xFF, 0xE6, 0xE6));
        return new SolidColorBrush(Color.FromRgb(0x6C, 0x74, 0x84));
    }

    public object[] ConvertBack(object value, Type[] targetTypes, object parameter, CultureInfo culture)
        => throw new NotSupportedException();
}

public sealed class ConnectionBrushConverter : IValueConverter
{
    public object Convert(object value, Type targetType, object parameter, CultureInfo culture)
        => new SolidColorBrush(value is true
            ? Color.FromRgb(0x22, 0xC5, 0x5E)
            : Color.FromRgb(0x48, 0x4E, 0x5C));

    public object ConvertBack(object value, Type targetType, object parameter, CultureInfo culture)
        => Binding.DoNothing;
}

public sealed class InitialLetterConverter : IValueConverter
{
    public object Convert(object value, Type targetType, object parameter, CultureInfo culture)
    {
        var s = value as string;
        if (string.IsNullOrWhiteSpace(s) || s.StartsWith("Select", StringComparison.OrdinalIgnoreCase))
            return "?";
        return char.ToUpperInvariant(s.Trim()[0]).ToString();
    }

    public object ConvertBack(object value, Type targetType, object parameter, CultureInfo culture)
        => Binding.DoNothing;
}

public sealed class ModuleBorderConverter : IValueConverter
{
    public object Convert(object value, Type targetType, object parameter, CultureInfo culture)
        => new SolidColorBrush(value is true
            ? Color.FromRgb(0x00, 0xC8, 0xFF)
            : Color.FromRgb(0x24, 0x2A, 0x36));

    public object ConvertBack(object value, Type targetType, object parameter, CultureInfo culture)
        => Binding.DoNothing;
}

public sealed class AssignActiveBrushConverter : IValueConverter
{
    public object Convert(object value, Type targetType, object parameter, CultureInfo culture)
        => new SolidColorBrush(value is true
            ? Color.FromRgb(0x10, 0x18, 0x20)
            : Color.FromRgb(0x12, 0x16, 0x1E));

    public object ConvertBack(object value, Type targetType, object parameter, CultureInfo culture)
        => Binding.DoNothing;
}
