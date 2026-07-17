using System.Diagnostics;
using System.IO;
using System.Reflection;
using System.Security.Principal;
using System.Windows;

namespace ArduinoMixer.Services;

/// <summary>
/// Extracts bundled CH340/CP210x driver packages and installs them via pnputil (elevated).
/// Called only after the main window is up and Arduino was not detected.
/// </summary>
public static class DriverInstaller
{
    private static readonly string AppDataDir =
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "ArduinoMixer");

    private static readonly string MarkerPath = Path.Combine(AppDataDir, "drivers-installed.flag");
    private static readonly string DeclinedPath = Path.Combine(AppDataDir, "drivers-declined.flag");

    private static int _offerInProgress;

    /// <summary>
    /// Ask to install drivers if Arduino is missing. Safe to call from UI thread;
    /// install runs in the background so the window stays responsive.
    /// </summary>
    public static void OfferIfDeviceMissing(Window owner)
    {
        if (Interlocked.CompareExchange(ref _offerInProgress, 1, 0) != 0)
            return;

        try
        {
            Directory.CreateDirectory(AppDataDir);
            if (File.Exists(MarkerPath) || File.Exists(DeclinedPath))
            {
                Interlocked.Exchange(ref _offerInProgress, 0);
                return;
            }

            var result = MessageBox.Show(
                owner,
                "Arduino was not detected on any COM port.\n\n" +
                "Install bundled USB-serial drivers (CH340 / CP210x)?\n" +
                "Windows will ask for administrator approval.\n\n" +
                "You can keep using the mixer without Arduino (PC-only).",
                "Arduino Mixer — Drivers",
                MessageBoxButton.YesNo,
                MessageBoxImage.Question);

            if (result != MessageBoxResult.Yes)
            {
                File.WriteAllText(DeclinedPath, DateTime.UtcNow.ToString("o"));
                Interlocked.Exchange(ref _offerInProgress, 0);
                return;
            }

            Task.Run(() =>
            {
                bool ok;
                string? error = null;
                try
                {
                    ok = InstallBundledDrivers();
                }
                catch (Exception ex)
                {
                    ok = false;
                    error = ex.Message;
                }

                owner.Dispatcher.Invoke(() =>
                {
                    try
                    {
                        if (ok)
                        {
                            File.WriteAllText(MarkerPath, DateTime.UtcNow.ToString("o"));
                            MessageBox.Show(
                                owner,
                                "Driver packages were submitted to Windows.\n" +
                                "Unplug and reconnect the Arduino, then wait a few seconds.",
                                "Arduino Mixer — Drivers",
                                MessageBoxButton.OK,
                                MessageBoxImage.Information);
                        }
                        else
                        {
                            MessageBox.Show(
                                owner,
                                "Could not install drivers automatically" +
                                (error is null ? "." : $":\n{error}") +
                                "\n\nThe app will keep running. Install CH340/CP210x manually if needed,\n" +
                                "or place INF/SYS/CAT next to the EXE under Drivers\\ and try again.",
                                "Arduino Mixer — Drivers",
                                MessageBoxButton.OK,
                                MessageBoxImage.Warning);
                        }
                    }
                    finally
                    {
                        Interlocked.Exchange(ref _offerInProgress, 0);
                    }
                });
            });
        }
        catch
        {
            Interlocked.Exchange(ref _offerInProgress, 0);
        }
    }

    public static bool InstallBundledDrivers()
    {
        var extractRoot = Path.Combine(Path.GetTempPath(), "ArduinoMixerDrivers", Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(extractRoot);
        try
        {
            var extracted = ExtractEmbeddedDrivers(extractRoot);
            if (extracted.Count == 0)
            {
                var side = Path.Combine(AppContext.BaseDirectory, "Drivers");
                if (Directory.Exists(side))
                    CopyTree(side, extractRoot);
                extracted = Directory.GetFiles(extractRoot, "*.inf", SearchOption.AllDirectories).ToList();
            }

            // Ignore placeholder text files mistaken as packages
            extracted = extracted
                .Where(p => !Path.GetFileName(p).StartsWith("PLACE_", StringComparison.OrdinalIgnoreCase))
                .ToList();

            if (extracted.Count == 0)
                return false;

            var allOk = true;
            foreach (var inf in extracted)
            {
                if (!RunPnPUtil(inf))
                    allOk = false;
            }
            return allOk;
        }
        finally
        {
            try { Directory.Delete(extractRoot, true); } catch { /* ignore */ }
        }
    }

    private static List<string> ExtractEmbeddedDrivers(string destRoot)
    {
        var asm = Assembly.GetExecutingAssembly();
        var prefix = "ArduinoMixer.Resources.Drivers.";
        var names = asm.GetManifestResourceNames()
            .Where(n => n.StartsWith(prefix, StringComparison.Ordinal))
            .Where(n => !n.EndsWith(".txt", StringComparison.OrdinalIgnoreCase) &&
                        !n.EndsWith(".md", StringComparison.OrdinalIgnoreCase))
            .ToList();

        var infs = new List<string>();
        foreach (var name in names)
        {
            var relative = name[prefix.Length..];
            var pathParts = relative.Split('.');
            if (pathParts.Length < 2)
                continue;

            string fileName;
            string folder;
            if (pathParts.Length >= 3 &&
                (pathParts[^1].Equals("inf", StringComparison.OrdinalIgnoreCase) ||
                 pathParts[^1].Equals("sys", StringComparison.OrdinalIgnoreCase) ||
                 pathParts[^1].Equals("cat", StringComparison.OrdinalIgnoreCase) ||
                 pathParts[^1].Equals("dll", StringComparison.OrdinalIgnoreCase)))
            {
                fileName = pathParts[^2] + "." + pathParts[^1];
                folder = string.Join(Path.DirectorySeparatorChar, pathParts[..^2]);
            }
            else
            {
                continue;
            }

            var dir = string.IsNullOrEmpty(folder) ? destRoot : Path.Combine(destRoot, folder);
            Directory.CreateDirectory(dir);
            var outPath = Path.Combine(dir, fileName);
            using var stream = asm.GetManifestResourceStream(name);
            if (stream is null)
                continue;
            using var fs = File.Create(outPath);
            stream.CopyTo(fs);
            if (fileName.EndsWith(".inf", StringComparison.OrdinalIgnoreCase))
                infs.Add(outPath);
        }

        return infs;
    }

    private static void CopyTree(string src, string dst)
    {
        foreach (var dir in Directory.GetDirectories(src, "*", SearchOption.AllDirectories))
        {
            var rel = Path.GetRelativePath(src, dir);
            Directory.CreateDirectory(Path.Combine(dst, rel));
        }
        foreach (var file in Directory.GetFiles(src, "*", SearchOption.AllDirectories))
        {
            var rel = Path.GetRelativePath(src, file);
            var target = Path.Combine(dst, rel);
            Directory.CreateDirectory(Path.GetDirectoryName(target)!);
            File.Copy(file, target, true);
        }
    }

    private static bool RunPnPUtil(string infPath)
    {
        var args = $"/add-driver \"{infPath}\" /install";
        var psi = new ProcessStartInfo
        {
            FileName = Path.Combine(Environment.SystemDirectory, "pnputil.exe"),
            Arguments = args,
            UseShellExecute = true,
            Verb = IsAdministrator() ? "" : "runas",
            WindowStyle = ProcessWindowStyle.Hidden
        };

        try
        {
            using var proc = Process.Start(psi);
            if (proc is null)
                return false;
            // Cap wait so a cancelled UAC cannot hang forever
            if (!proc.WaitForExit(60_000))
            {
                try { proc.Kill(true); } catch { /* ignore */ }
                return false;
            }
            return proc.ExitCode is 0 or 259 or 3010;
        }
        catch
        {
            return false;
        }
    }

    private static bool IsAdministrator()
    {
        try
        {
            using var id = WindowsIdentity.GetCurrent();
            var principal = new WindowsPrincipal(id);
            return principal.IsInRole(WindowsBuiltInRole.Administrator);
        }
        catch
        {
            return false;
        }
    }
}
