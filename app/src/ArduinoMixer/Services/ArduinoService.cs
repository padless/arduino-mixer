using System.IO.Ports;
using System.Text;

namespace ArduinoMixer.Services;

public sealed class ArduinoService : IDisposable
{
    public static readonly int[] BaudCandidates = { 115200, 250000 };
    public const int ChannelCount = MixerConstants.NumChannels;
    public const int PhysicalCount = MixerConstants.NumPhysical;

    private readonly object _sync = new();
    private SerialPort? _port;
    private Thread? _thread;
    private volatile bool _running;
    private readonly int[] _lastVol = Enumerable.Repeat(-1, PhysicalCount).ToArray();
    private readonly int[] _lastMute = Enumerable.Repeat(-1, PhysicalCount).ToArray();
    private string _portName = "";
    private int _baud;

    public bool IsConnected
    {
        get { lock (_sync) return _port is { IsOpen: true }; }
    }

    public string PortName
    {
        get
        {
            lock (_sync)
            {
                if (string.IsNullOrEmpty(_portName))
                    return "";
                return _baud > 0 ? $"{_portName} @ {_baud}" : _portName;
            }
        }
    }

    /// <summary>Physical slider index, volume 0–100.</summary>
    public event Action<int, int>? VolumeReceived;
    /// <summary>Physical slider index, mute 0/1.</summary>
    public event Action<int, int>? MuteReceived;
    /// <summary>Physical slider confirmed during ASSIGN mode.</summary>
    public event Action<int>? AssignReceived;
    /// <summary>LED states for physical sliders (length = PhysicalCount).</summary>
    public event Action<int[]>? LedReceived;
    public event Action? ConnectionChanged;

    public void Start()
    {
        if (_running)
            return;
        _running = true;
        _thread = new Thread(Worker) { IsBackground = true, Name = "ArduinoSerial" };
        _thread.Start();
    }

    public void Stop()
    {
        _running = false;
        ClosePort();
        _thread?.Join(2000);
        _thread = null;
    }

    /// <summary>Send volume/mute for a physical slider.</summary>
    public void SendChannel(int physical, float volume, bool muted)
    {
        if (physical < 0 || physical >= PhysicalCount)
            return;
        var pct = (int)Math.Clamp(Math.Round(volume * 100.0), 0, 100);
        WriteLine($"S,{physical},{pct},{(muted ? 1 : 0)}");
    }

    public void SendBinding(int physical, int logical)
    {
        if (physical < 0 || physical >= PhysicalCount)
            return;
        WriteLine($"B,{physical},{logical}");
    }

    public void SendAssign(bool on) => WriteLine(on ? "ASSIGN" : "ASSIGN,OFF");

    public void SendVolumeStep(int stepPercent)
    {
        stepPercent = Math.Clamp(stepPercent, 1, 50);
        WriteLine($"STEP,{stepPercent}");
    }

    private void Worker()
    {
        while (_running)
        {
            if (!IsConnected)
            {
                if (!TryAutodetect())
                {
                    Thread.Sleep(1000);
                    continue;
                }
                ConnectionChanged?.Invoke();
            }

            try
            {
                ReadLoop();
            }
            catch
            {
                // reconnect
            }

            ClosePort();
            ConnectionChanged?.Invoke();
            if (_running)
                Thread.Sleep(500);
        }
    }

    private void ReadLoop()
    {
        var buf = new StringBuilder();
        while (_running && IsConnected)
        {
            int b;
            try
            {
                b = _port!.ReadByte();
            }
            catch (TimeoutException)
            {
                continue;
            }
            catch
            {
                break;
            }

            if (b < 0)
                break;

            var ch = (char)b;
            if (ch is '\n' or '\r')
            {
                if (buf.Length == 0)
                    continue;
                HandleLine(buf.ToString());
                buf.Clear();
            }
            else if (buf.Length < 96)
            {
                buf.Append(ch);
            }
            else
            {
                buf.Clear();
            }
        }
    }

    private void HandleLine(string line)
    {
        line = line.Trim();
        if (line.Length == 0)
            return;

        if (line.StartsWith('V') && line.Contains(':'))
        {
            var parts = line[1..].Split(':');
            if (parts.Length == 2 &&
                int.TryParse(parts[0], out var phys) &&
                int.TryParse(parts[1], out var vol) &&
                phys >= 0 && phys < PhysicalCount)
            {
                vol = Math.Clamp(vol, 0, 100);
                if (_lastVol[phys] != vol)
                {
                    _lastVol[phys] = vol;
                    VolumeReceived?.Invoke(phys, vol);
                }
            }
            return;
        }

        if (line.StartsWith('M') && line.Contains(':'))
        {
            var parts = line[1..].Split(':');
            if (parts.Length == 2 &&
                int.TryParse(parts[0], out var phys) &&
                int.TryParse(parts[1], out var mute) &&
                phys >= 0 && phys < PhysicalCount)
            {
                mute = mute != 0 ? 1 : 0;
                if (_lastMute[phys] != mute)
                {
                    _lastMute[phys] = mute;
                    MuteReceived?.Invoke(phys, mute);
                }
            }
            return;
        }

        if (line.StartsWith("A:", StringComparison.Ordinal))
        {
            if (int.TryParse(line[2..], out var phys) && phys >= 0 && phys < PhysicalCount)
                AssignReceived?.Invoke(phys);
            return;
        }

        if (line.StartsWith("LS,", StringComparison.Ordinal))
        {
            var parts = line.Split(',');
            if (parts.Length >= PhysicalCount + 1)
            {
                var states = new int[PhysicalCount];
                var ok = true;
                for (var i = 0; i < PhysicalCount; i++)
                {
                    if (!int.TryParse(parts[i + 1], out states[i]))
                    {
                        ok = false;
                        break;
                    }
                }
                if (ok)
                    LedReceived?.Invoke(states);
            }
            return;
        }

        if (line == "READY")
        {
            for (var i = 0; i < PhysicalCount; i++)
            {
                _lastVol[i] = -1;
                _lastMute[i] = -1;
            }
        }
    }

    private bool TryAutodetect()
    {
        string[] ports;
        try
        {
            ports = SerialPort.GetPortNames();
        }
        catch
        {
            return false;
        }

        foreach (var name in RankPorts(ports))
        {
            foreach (var baud in BaudCandidates)
            {
                if (!_running)
                    return false;
                if (ProbePort(name, baud))
                    return true;
            }
        }
        return false;
    }

    /// <summary>Prefer Arduino / CH340 / CP210x / USB-Serial descriptions (Qt port finder).</summary>
    private static IEnumerable<string> RankPorts(IEnumerable<string> ports)
    {
        var scored = new List<(int Score, string Name)>();
        foreach (var name in ports)
        {
            var score = 0;
            try
            {
                using var searcher = new System.Management.ManagementObjectSearcher(
                    $"SELECT * FROM Win32_PnPEntity WHERE Name LIKE '%({name})%'");
                foreach (var obj in searcher.Get())
                {
                    var desc = (obj["Name"]?.ToString() ?? "") + " " + (obj["Description"]?.ToString() ?? "");
                    var d = desc.ToLowerInvariant();
                    if (d.Contains("arduino")) score += 100;
                    if (d.Contains("ch340") || d.Contains("ch341")) score += 80;
                    if (d.Contains("cp210")) score += 80;
                    if (d.Contains("usb-serial") || d.Contains("usb serial")) score += 60;
                    if (d.Contains("usb")) score += 10;
                    break;
                }
            }
            catch
            {
                // WMI optional — fall back to name sort
            }
            scored.Add((score, name));
        }

        return scored
            .OrderByDescending(x => x.Score)
            .ThenBy(x => x.Name, StringComparer.OrdinalIgnoreCase)
            .Select(x => x.Name);
    }

    private bool ProbePort(string name, int baud)
    {
        SerialPort? port = null;
        try
        {
            port = new SerialPort(name, baud, Parity.None, 8, StopBits.One)
            {
                Handshake = Handshake.None,
                DtrEnable = true,
                RtsEnable = true,
                ReadTimeout = 40,
                WriteTimeout = 200,
                ReadBufferSize = 512,
                WriteBufferSize = 256,
                NewLine = "\n",
                Encoding = Encoding.ASCII
            };
            port.Open();

            Thread.Sleep(1200);
            try { port.DiscardInBuffer(); } catch { /* ignore */ }

            port.Write("HELLO\n");
            if (!WaitForReady(port, 1500))
            {
                Thread.Sleep(200);
                port.Write("HELLO\n");
                if (!WaitForReady(port, 1200))
                {
                    port.Close();
                    port.Dispose();
                    return false;
                }
            }

            lock (_sync)
            {
                _port = port;
                _portName = name;
                _baud = baud;
            }
            return true;
        }
        catch
        {
            try { port?.Dispose(); } catch { /* ignore */ }
            return false;
        }
    }

    private static bool WaitForReady(SerialPort port, int timeoutMs)
    {
        var deadline = Environment.TickCount64 + timeoutMs;
        var buf = new StringBuilder();
        while (Environment.TickCount64 < deadline)
        {
            try
            {
                var b = port.ReadByte();
                var ch = (char)b;
                if (ch is '\n' or '\r')
                {
                    var line = buf.ToString().Trim();
                    buf.Clear();
                    if (line == "READY" || line.EndsWith("READY", StringComparison.Ordinal))
                        return true;
                }
                else if (buf.Length < 64)
                {
                    buf.Append(ch);
                }
                else
                {
                    buf.Clear();
                }
            }
            catch (TimeoutException)
            {
            }
            catch
            {
                return false;
            }
        }
        return false;
    }

    private void WriteLine(string line)
    {
        lock (_sync)
        {
            if (_port is not { IsOpen: true })
                return;
            try
            {
                _port.Write(line.EndsWith('\n') ? line : line + "\n");
            }
            catch
            {
                // worker reconnects
            }
        }
    }

    private void ClosePort()
    {
        lock (_sync)
        {
            try
            {
                if (_port is { IsOpen: true })
                    _port.Close();
            }
            catch { /* ignore */ }
            try { _port?.Dispose(); } catch { /* ignore */ }
            _port = null;
            _portName = "";
            _baud = 0;
        }
    }

    public void Dispose() => Stop();
}
