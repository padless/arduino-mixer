using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using ArduinoMixer.Models;
using NAudio.CoreAudioApi;

namespace ArduinoMixer.Services;

public sealed class AudioService : IDisposable
{
    private readonly object _sync = new();
    private MMDeviceEnumerator? _enumerator;
    private MMDevice? _device;
    private AudioSessionManager? _sessionManager;
    private readonly ChannelBinding[] _bindings =
    {
        new(), new(), new(), new(), new(), new()
    };
    private bool _disposed;
    private bool _initialized;

    private sealed class ChannelBinding
    {
        public uint ProcessId;
        public string ProcessName = "";
        public AudioSessionControl? Session;
    }

    public bool IsReady => _initialized && !_disposed && _sessionManager is not null;

    public void Init()
    {
        _enumerator = new MMDeviceEnumerator();
        _device = _enumerator.GetDefaultAudioEndpoint(DataFlow.Render, Role.Multimedia);
        _sessionManager = _device.AudioSessionManager;
        _initialized = true;
    }

    public IReadOnlyList<AudioSessionInfo> GetSessions()
    {
        lock (_sync)
        {
            if (!IsReady)
                return Array.Empty<AudioSessionInfo>();

            var list = new List<AudioSessionInfo>();
            SessionCollection? sessions;
            try
            {
                sessions = _sessionManager!.Sessions;
            }
            catch
            {
                return Array.Empty<AudioSessionInfo>();
            }

            for (var i = 0; i < sessions.Count; i++)
            {
                AudioSessionControl? s = null;
                try
                {
                    s = sessions[i];
                    if (s.IsSystemSoundsSession)
                        continue;

                    uint pid = 0;
                    try { pid = (uint)s.GetProcessID; } catch { continue; }
                    if (pid == 0)
                        continue;

                    var exePath = GetProcessPath(pid);
                    var processName = string.IsNullOrEmpty(exePath)
                        ? $"pid_{pid}.exe"
                        : Path.GetFileName(exePath);
                    var iconPath = "";
                    try { iconPath = s.IconPath ?? ""; } catch { /* optional */ }
                    if (string.IsNullOrWhiteSpace(iconPath))
                        iconPath = exePath;

                    var display = ResolveDisplayName(pid, exePath, s.DisplayName ?? "");
                    list.Add(new AudioSessionInfo
                    {
                        ProcessId = pid,
                        ProcessName = processName,
                        DisplayName = display,
                        ExePath = exePath,
                        IconPath = iconPath
                    });
                }
                catch
                {
                    // skip broken session
                }
                finally
                {
                    s?.Dispose();
                }
            }

            return list
                .GroupBy(x => x.ProcessId)
                .Select(g => g.First())
                .OrderBy(x => x.DisplayName, StringComparer.OrdinalIgnoreCase)
                .ToList();
        }
    }

    public void Refresh()
    {
        lock (_sync)
        {
            if (_enumerator is null || !_initialized)
                return;

            try
            {
                // Soft path (Qt refresh_bound_sessions): keep endpoint alive, re-resolve sessions by PID.
                try
                {
                    _sessionManager?.RefreshSessions();
                }
                catch
                {
                    // older NAudio / COM — fall through to soft rebind with current enumerator
                }

                for (var i = 0; i < _bindings.Length; i++)
                {
                    if (_bindings[i].ProcessId == 0 && string.IsNullOrEmpty(_bindings[i].ProcessName))
                        continue;
                    SoftRebindLocked(i);
                }
            }
            catch
            {
                RecoverEndpointLocked();
            }
        }
    }

    private void RecoverEndpointLocked()
    {
        try
        {
            _sessionManager?.Dispose();
            _device?.Dispose();
            _device = _enumerator!.GetDefaultAudioEndpoint(DataFlow.Render, Role.Multimedia);
            _sessionManager = _device.AudioSessionManager;
            _initialized = true;
            for (var i = 0; i < _bindings.Length; i++)
            {
                if (_bindings[i].ProcessId != 0 || !string.IsNullOrEmpty(_bindings[i].ProcessName))
                    RebindLocked(i);
            }
        }
        catch
        {
            // keep previous bindings if recovery fails
        }
    }

    /// <summary>Keep session if still valid; otherwise rebind without recreating the device.</summary>
    private bool SoftRebindLocked(int channel)
    {
        var binding = _bindings[channel];
        var session = binding.Session;
        if (session is not null)
        {
            try
            {
                var pid = (uint)session.GetProcessID;
                var stillWanted = binding.ProcessId != 0
                    ? pid == binding.ProcessId
                    : string.Equals(GetProcessName(pid), binding.ProcessName, StringComparison.OrdinalIgnoreCase);
                if (stillWanted)
                {
                    _ = session.SimpleAudioVolume.Volume;
                    return true;
                }
            }
            catch
            {
                // stale COM pointer
            }
        }

        return RebindLocked(channel);
    }

    public void SetChannelBinding(int channel, uint processId, string? processName)
    {
        if (channel < 0 || channel >= 6)
            return;
        lock (_sync)
        {
            if (!IsReady)
                return;
            ReleaseBindingLocked(channel);
            _bindings[channel].ProcessId = processId;
            _bindings[channel].ProcessName = processName ?? "";
            if (processId != 0 || !string.IsNullOrEmpty(processName))
                RebindLocked(channel);
        }
    }

    public bool TryReadChannel(int channel, out float volume, out bool muted)
    {
        volume = 0.75f;
        muted = false;
        if (channel < 0 || channel >= 6)
            return false;
        lock (_sync)
        {
            var session = _bindings[channel].Session;
            if (session is null)
            {
                if (!RebindLocked(channel))
                    return false;
                session = _bindings[channel].Session;
            }
            if (session is null)
                return false;
            try
            {
                volume = session.SimpleAudioVolume.Volume;
                muted = session.SimpleAudioVolume.Mute;
                return true;
            }
            catch
            {
                ReleaseBindingLocked(channel);
                return false;
            }
        }
    }

    public bool ApplyChannel(int channel, float volume, bool muted)
    {
        if (channel < 0 || channel >= 6)
            return false;
        lock (_sync)
        {
            var session = _bindings[channel].Session;
            if (session is null && !RebindLocked(channel))
                return false;
            session = _bindings[channel].Session;
            if (session is null)
                return false;
            try
            {
                volume = Math.Clamp(volume, 0f, 1f);
                session.SimpleAudioVolume.Volume = volume;
                session.SimpleAudioVolume.Mute = muted;
                return true;
            }
            catch
            {
                ReleaseBindingLocked(channel);
                return false;
            }
        }
    }

    public bool TryReadMaster(out float volume, out bool muted)
    {
        volume = 0.75f;
        muted = false;
        lock (_sync)
        {
            EnsureAlive();
            try
            {
                volume = _device!.AudioEndpointVolume.MasterVolumeLevelScalar;
                muted = _device.AudioEndpointVolume.Mute;
                return true;
            }
            catch
            {
                return false;
            }
        }
    }

    public bool ApplyMaster(float volume, bool muted)
    {
        lock (_sync)
        {
            if (_disposed || _device is null)
                return false;
            try
            {
                _device.AudioEndpointVolume.MasterVolumeLevelScalar = Math.Clamp(volume, 0f, 1f);
                _device.AudioEndpointVolume.Mute = muted;
                return true;
            }
            catch
            {
                return false;
            }
        }
    }

    public float ReadChannelPeak(int channel)
    {
        if (channel < 0 || channel >= 6)
            return 0f;
        lock (_sync)
        {
            var session = _bindings[channel].Session;
            if (session is null)
                return 0f;
            try
            {
                return MeterBallistics.Gate(session.AudioMeterInformation.MasterPeakValue);
            }
            catch
            {
                return 0f;
            }
        }
    }

    public float ReadMasterPeak()
    {
        lock (_sync)
        {
            try
            {
                return MeterBallistics.Gate(_device?.AudioMeterInformation.MasterPeakValue ?? 0f);
            }
            catch
            {
                return 0f;
            }
        }
    }

    private bool RebindLocked(int channel)
    {
        ReleaseBindingLocked(channel);
        var wantPid = _bindings[channel].ProcessId;
        var wantName = _bindings[channel].ProcessName;
        if (wantPid == 0 && string.IsNullOrEmpty(wantName))
            return false;

        var sessions = _sessionManager!.Sessions;
        for (var i = 0; i < sessions.Count; i++)
        {
            var s = sessions[i];
            if (s.IsSystemSoundsSession)
            {
                s.Dispose();
                continue;
            }

            uint pid = 0;
            try { pid = (uint)s.GetProcessID; } catch { s.Dispose(); continue; }

            var match = wantPid != 0
                ? pid == wantPid
                : string.Equals(GetProcessName(pid), wantName, StringComparison.OrdinalIgnoreCase);

            if (!match)
            {
                s.Dispose();
                continue;
            }

            _bindings[channel].Session = s;
            _bindings[channel].ProcessId = pid;
            if (string.IsNullOrEmpty(_bindings[channel].ProcessName))
                _bindings[channel].ProcessName = GetProcessName(pid);
            return true;
        }

        return false;
    }

    private void ReleaseBindingLocked(int channel)
    {
        _bindings[channel].Session?.Dispose();
        _bindings[channel].Session = null;
    }

    private void EnsureAlive()
    {
        ObjectDisposedException.ThrowIf(_disposed, this);
        if (!_initialized || _sessionManager is null || _device is null)
            throw new InvalidOperationException("AudioService not initialized");
    }

    private static string GetProcessPath(uint pid)
    {
        try
        {
            using var p = Process.GetProcessById((int)pid);
            return p.MainModule?.FileName ?? "";
        }
        catch
        {
            return QueryFullProcessImageName(pid);
        }
    }

    private static string GetProcessName(uint pid)
    {
        var path = GetProcessPath(pid);
        return string.IsNullOrEmpty(path) ? "" : Path.GetFileName(path);
    }

    private static string ResolveDisplayName(uint pid, string exePath, string sessionName)
    {
        var display = (sessionName ?? "").Trim();
        if (display.Contains("audiodg.exe", StringComparison.OrdinalIgnoreCase))
            display = "";

        if (!string.IsNullOrEmpty(display) && !string.IsNullOrEmpty(exePath))
        {
            var exe = Path.GetFileName(exePath);
            if (string.Equals(display, exe, StringComparison.OrdinalIgnoreCase))
                display = "";
        }

        if (string.IsNullOrEmpty(display) && !string.IsNullOrEmpty(exePath))
        {
            var fromVer = FriendlyNameFromExe(exePath);
            if (!string.IsNullOrEmpty(fromVer))
                display = fromVer;
        }

        if (string.IsNullOrEmpty(display) && !string.IsNullOrEmpty(exePath))
        {
            var baseName = Path.GetFileNameWithoutExtension(exePath);
            display = string.IsNullOrEmpty(baseName) ? Path.GetFileName(exePath) : baseName;
        }

        if (string.IsNullOrEmpty(display))
            display = pid != 0 ? $"Process {pid}" : "System Sounds";

        return display;
    }

    private static string FriendlyNameFromExe(string exePath)
    {
        try
        {
            var info = FileVersionInfo.GetVersionInfo(exePath);
            var name = info.FileDescription;
            if (string.IsNullOrWhiteSpace(name))
                name = info.ProductName;
            return (name ?? "").Trim();
        }
        catch
        {
            return "";
        }
    }

    private static string QueryFullProcessImageName(uint pid)
    {
        var h = OpenProcess(0x1000, false, pid); // PROCESS_QUERY_LIMITED_INFORMATION
        if (h == IntPtr.Zero)
            return "";
        try
        {
            var sb = new StringBuilder(1024);
            var size = sb.Capacity;
            if (!QueryFullProcessImageName(h, 0, sb, ref size))
                return "";
            return sb.ToString();
        }
        finally
        {
            CloseHandle(h);
        }
    }

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr OpenProcess(uint dwDesiredAccess, bool bInheritHandle, uint dwProcessId);

    [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    private static extern bool QueryFullProcessImageName(IntPtr hProcess, int dwFlags, StringBuilder lpExeName, ref int lpdwSize);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool CloseHandle(IntPtr hObject);

    public void Dispose()
    {
        if (_disposed)
            return;
        _disposed = true;
        lock (_sync)
        {
            for (var i = 0; i < _bindings.Length; i++)
                ReleaseBindingLocked(i);
            _sessionManager?.Dispose();
            _device?.Dispose();
            _enumerator?.Dispose();
        }
    }
}
