using System.Drawing;
using System.IO;
using System.Runtime.InteropServices;
using System.Windows;
using System.Windows.Interop;
using System.Windows.Media;
using System.Windows.Media.Imaging;

namespace ArduinoMixer.Helpers;

public static class IconHelper
{
    // Bump cache when extraction size/quality changes
    private static readonly Dictionary<string, ImageSource> Cache = new(StringComparer.OrdinalIgnoreCase);

    public static ImageSource? GetIcon(string? iconPath, string? exePath)
    {
        var key = !string.IsNullOrWhiteSpace(iconPath) ? iconPath :
                  !string.IsNullOrWhiteSpace(exePath) ? exePath : null;
        if (key is null)
            return null;

        var cacheKey = "v2:" + key;
        if (Cache.TryGetValue(cacheKey, out var cached))
            return cached;

        try
        {
            var path = key;
            var index = 0;
            var comma = key.LastIndexOf(',');
            if (comma > 0 && int.TryParse(key.AsSpan(comma + 1), out var idx))
            {
                path = key[..comma];
                index = idx;
            }

            if (!File.Exists(path))
            {
                if (!string.IsNullOrWhiteSpace(exePath) && File.Exists(exePath))
                    path = exePath;
                else
                    return null;
            }

            using var icon = ExtractPreferredIcon(path, index) ?? Icon.ExtractAssociatedIcon(path);
            if (icon is null)
                return null;

            // Keep native icon pixels — avoid forced 16×16 downsample that softens glyphs
            var source = Imaging.CreateBitmapSourceFromHIcon(
                icon.Handle,
                Int32Rect.Empty,
                BitmapSizeOptions.FromEmptyOptions());
            source.Freeze();
            Cache[cacheKey] = source;
            return source;
        }
        catch
        {
            return null;
        }
    }

    private static Icon? ExtractPreferredIcon(string path, int index)
    {
        var large = IntPtr.Zero;
        var small = IntPtr.Zero;
        try
        {
            var count = ExtractIconEx(path, index, out large, out small, 1);
            if (count <= 0)
                return null;

            // Prefer large (usually 32×32) for sharper downscale to UI size
            if (large != IntPtr.Zero)
            {
                var icon = (Icon)Icon.FromHandle(large).Clone();
                if (small != IntPtr.Zero)
                    DestroyIcon(small);
                DestroyIcon(large);
                large = IntPtr.Zero;
                small = IntPtr.Zero;
                return icon;
            }

            if (small == IntPtr.Zero)
                return null;
            var smallIcon = (Icon)Icon.FromHandle(small).Clone();
            DestroyIcon(small);
            small = IntPtr.Zero;
            return smallIcon;
        }
        finally
        {
            if (large != IntPtr.Zero)
                DestroyIcon(large);
            if (small != IntPtr.Zero)
                DestroyIcon(small);
        }
    }

    [DllImport("shell32.dll", CharSet = CharSet.Unicode)]
    private static extern uint ExtractIconEx(string lpszFile, int nIconIndex, out IntPtr phiconLarge, out IntPtr phiconSmall, uint nIcons);

    [DllImport("user32.dll", SetLastError = true)]
    private static extern bool DestroyIcon(IntPtr hIcon);
}
