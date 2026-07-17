using System.Windows.Threading;
using ArduinoMixer.Controls;
using ArduinoMixer.Helpers;
using ArduinoMixer.Models;
using ArduinoMixer.Services;
using ArduinoMixer.ViewModels;

namespace ArduinoMixer;

/// <summary>
/// Orchestrates audio + Arduino + physical↔logical bindings (Qt MixerBackend parity).
/// </summary>
public sealed class MixerController : IDisposable
{
    private readonly MainViewModel _vm;
    private readonly AudioService _audio = new();
    private readonly ArduinoService _arduino = new();
    private readonly BindingMap _bindings = new();
    private readonly int[] _physLed = new int[MixerConstants.NumPhysical];
    private readonly Dispatcher _dispatcher;

    private readonly DispatcherTimer _refreshTimer = new() { Interval = TimeSpan.FromMilliseconds(500) };
    private readonly DispatcherTimer _meterTimer = new() { Interval = TimeSpan.FromMilliseconds(33) };
    private readonly DispatcherTimer _statusTimer = new() { Interval = TimeSpan.FromMilliseconds(250) };

    private bool _suppressUiEvents;
    private bool _ready;
    private bool _started;
    private bool _wasMonitoring;
    private bool _disposed;
    private readonly Action _onConnectionChanged;
    private List<(uint Pid, string Display, string Icon, string Exe)> _sessionSignature = new();

    /// <summary>Ignore Arduino mute reports while the UI fader is driving this physical channel.</summary>
    private readonly long[] _ignoreHwMuteUntilMs = new long[MixerConstants.NumPhysical];
    private readonly long[] _lastHwVolumeSendMs = new long[MixerConstants.NumPhysical];
    private readonly float?[] _pendingHwVolume = new float?[MixerConstants.NumPhysical];
    private readonly bool[] _pendingHwMute = new bool[MixerConstants.NumPhysical];
    private const int HwVolumeMinIntervalMs = 40;
    private const int HwMuteIgnoreMs = 450;

    public MixerController(MainViewModel vm, Dispatcher dispatcher)
    {
        _vm = vm;
        _dispatcher = dispatcher;
        _onConnectionChanged = () => _dispatcher.Invoke(OnArduinoConnectionChanged);
    }

    public AudioService Audio => _audio;
    public ArduinoService Arduino => _arduino;
    public bool IsReady => _ready;
    public bool SuppressUiEvents => _suppressUiEvents;
    public bool MonitoringActive => _vm.MonitoringActive;

    public void Start()
    {
        if (_started)
            return;
        _started = true;

        try
        {
            _audio.Init();
            if (_audio.TryReadMaster(out var mv, out var mm))
            {
                _vm.Master.Volume = mv;
                _vm.Master.Muted = mm;
            }
        }
        catch (Exception ex)
        {
            AudioInitError = ex;
        }

        ApplyDefaultBindings(sync: false);

        ConsoleFader.RemoteStepPercent = _vm.Settings.SliderStepPercent;
        _vm.Settings.StepChanged += OnSliderStepChanged;
        _vm.Settings.SaveVolumesInPresetsChanged += OnSaveVolumesInPresetsChanged;

        _arduino.VolumeReceived += OnArduinoVolume;
        _arduino.MuteReceived += OnArduinoMute;
        _arduino.AssignReceived += OnArduinoAssign;
        _arduino.LedReceived += OnArduinoLed;
        _arduino.ConnectionChanged += _onConnectionChanged;
        _arduino.Start();

        _refreshTimer.Tick += (_, _) => RefreshSessionsAndVolumes();
        _meterTimer.Tick += (_, _) => UpdateMeters();
        _statusTimer.Tick += (_, _) => UpdateConnectionStatus();
        _refreshTimer.Start();
        _meterTimer.Start();
        _statusTimer.Start();

        RefreshSessionsAndVolumes();
        UpdateConnectionStatus();
        RefreshAssignLabels();
        RestoreLastBindings();
        RefreshPresetMatch();
        _ready = true;
    }

    public Exception? AudioInitError { get; private set; }

    public void Dispose()
    {
        if (_disposed)
            return;
        _disposed = true;
        _ready = false;
        _refreshTimer.Stop();
        _meterTimer.Stop();
        _statusTimer.Stop();
        _vm.Settings.StepChanged -= OnSliderStepChanged;
        _vm.Settings.SaveVolumesInPresetsChanged -= OnSaveVolumesInPresetsChanged;
        _arduino.VolumeReceived -= OnArduinoVolume;
        _arduino.MuteReceived -= OnArduinoMute;
        _arduino.AssignReceived -= OnArduinoAssign;
        _arduino.LedReceived -= OnArduinoLed;
        _arduino.ConnectionChanged -= _onConnectionChanged;
        _arduino.Dispose();
        _audio.Dispose();
    }

    public void RebuildSessionOptions(bool force = true)
    {
        var sessions = _audio.GetSessions();
        var sig = sessions
            .Select(s => (s.ProcessId, s.DisplayName, s.IconPath, s.ExePath))
            .ToList();
        if (!force && sig.SequenceEqual(_sessionSignature))
            return;
        _sessionSignature = sig;

        _vm.SessionOptions.Clear();
        _vm.SessionOptions.Add(new SessionOptionViewModel { Label = "(none)", Session = null });
        foreach (var s in sessions)
        {
            _vm.SessionOptions.Add(new SessionOptionViewModel
            {
                Label = string.IsNullOrWhiteSpace(s.DisplayName) ? s.ProcessName : s.DisplayName,
                Session = s,
                Icon = IconHelper.GetIcon(s.IconPath, s.ExePath)
            });
        }
    }

    public void SetMasterVolumeFromUi(float volume)
    {
        if (!_ready || _suppressUiEvents)
            return;
        _audio.ApplyMaster(volume, _vm.Master.Muted);
        SendPhysicalIfMapped(MixerConstants.LogicalMaster, volume, _vm.Master.Muted);
    }

    public void FlushMasterVolumeToHardware()
        => FlushPhysicalVolume(MixerConstants.LogicalMaster, _vm.Master.Volume, _vm.Master.Muted);

    public void ToggleMasterMute()
    {
        if (MonitoringActive)
            return;
        _vm.Master.Muted = !_vm.Master.Muted;
        _audio.ApplyMaster(_vm.Master.Volume, _vm.Master.Muted);
        FlushPhysicalVolume(MixerConstants.LogicalMaster, _vm.Master.Volume, _vm.Master.Muted);
    }

    public void SetChannelVolumeFromUi(ChannelViewModel ch)
    {
        if (!_ready || _suppressUiEvents || !ch.IsBound)
            return;
        ch.NotifyVolumePercent();
        _audio.ApplyChannel(ch.Index, ch.Volume, ch.Muted);
        SendPhysicalIfMapped(ch.Index, ch.Volume, ch.Muted);
        if (_vm.Settings.SaveVolumesInPresets)
            RefreshPresetMatch();
    }

    public void FlushChannelVolumeToHardware(ChannelViewModel ch)
    {
        if (!ch.IsBound)
            return;
        FlushPhysicalVolume(ch.Index, ch.Volume, ch.Muted);
    }

    public void ToggleChannelMute(ChannelViewModel ch)
    {
        if (!ch.IsBound || MonitoringActive)
            return;
        ch.Muted = !ch.Muted;
        ch.NotifyMuteLabel();
        _audio.ApplyChannel(ch.Index, ch.Volume, ch.Muted);
        FlushPhysicalVolume(ch.Index, ch.Volume, ch.Muted);
        if (_vm.Settings.SaveVolumesInPresets)
            RefreshPresetMatch();
    }

    public void StartOrCancelAssign(int target)
    {
        if (_vm.AssignTarget == target)
        {
            _vm.AssignTarget = -1;
            _arduino.SendAssign(false);
        }
        else
        {
            _vm.AssignTarget = target;
            _arduino.SendAssign(true);
        }
        RefreshAssignLabels();
    }

    public void BindSession(int channelIndex, SessionOptionViewModel opt)
    {
        if (channelIndex < 0 || channelIndex >= _vm.Channels.Count)
            return;

        var ch = _vm.Channels[channelIndex];
        if (opt.IsNone || opt.Session is null)
        {
            ClearChannel(channelIndex);
            SyncHardwareBindings();
            UpdateConnectionStatus();
            PersistLastBindings();
            return;
        }

        var live = ResolveLiveSession(opt.Session);
        var duplicate = FindChannelWithSession(live.ProcessId, live.ProcessName, skip: channelIndex);
        if (duplicate >= 0)
        {
            if (ch.IsBound)
                SwapChannels(channelIndex, duplicate);
            else
            {
                ClearChannel(duplicate);
                ApplySessionToChannel(channelIndex, live);
            }
        }
        else
        {
            ApplySessionToChannel(channelIndex, live);
        }

        SyncHardwareBindings();
        UpdateConnectionStatus();
        PersistLastBindings();
    }

    public void SaveCurrentAsPreset(string name)
    {
        name = PresetsViewModel.ClampPresetName(name);
        if (string.IsNullOrWhiteSpace(name))
            return;

        var store = _vm.Presets.Store;
        var dto = new BindingPresetDto
        {
            Id = Guid.NewGuid().ToString("N"),
            Name = name,
            Channels = CaptureBindings()
        };
        store.Presets.Add(dto);
        store.ActivePresetId = dto.Id;
        store.LastBindings = dto.Channels.Select(CloneBinding).ToList();
        store.Save();
        _vm.Presets.ReloadFromStore();
        _vm.Presets.SelectMatching(dto.Id);
    }

    public void OverwriteActivePreset()
    {
        var selected = _vm.Presets.Selected;
        if (selected is null)
            return;

        var store = _vm.Presets.Store;
        var preset = store.Presets.FirstOrDefault(p => p.Id == selected.Id);
        if (preset is null)
            return;

        preset.Channels = CaptureBindings();
        store.LastBindings = preset.Channels.Select(CloneBinding).ToList();
        store.ActivePresetId = preset.Id;
        store.Save();

        selected.ReplaceIcons(PresetsViewModel.LoadIcons(preset));
        _vm.Presets.MarkClean();
        UpdateConnectionStatus();
    }

    public void ApplyPreset(string presetId)
    {
        var preset = _vm.Presets.Store.Presets.FirstOrDefault(p => p.Id == presetId);
        if (preset is null)
            return;
        ApplyBindings(preset.Channels);
        _vm.Presets.Store.LastBindings = preset.Channels.Select(CloneBinding).ToList();
        _vm.Presets.Store.ActivePresetId = presetId;
        _vm.Presets.Store.Save();
        _vm.Presets.SelectMatching(presetId);
        SyncHardwareBindings();
        UpdateConnectionStatus();
    }

    public void DeletePreset(string presetId)
    {
        var store = _vm.Presets.Store;
        store.Presets.RemoveAll(p => p.Id == presetId);
        if (store.ActivePresetId == presetId)
            store.ActivePresetId = null;
        store.Save();
        _vm.Presets.RemoveLocal(presetId);
        RefreshPresetMatch();
    }

    private void PersistLastBindings()
    {
        var store = _vm.Presets.Store;
        store.LastBindings = CaptureBindings();
        store.Save();
        RefreshPresetMatch();
    }

    private void RestoreLastBindings()
    {
        var last = _vm.Presets.Store.LastBindings;
        if (last is null || last.Count == 0)
            return;
        ApplyBindings(last);
        SyncHardwareBindings();
        UpdateConnectionStatus();
    }

    private List<ChannelBindingDto> CaptureBindings()
    {
        var includeVolumes = _vm.Settings.SaveVolumesInPresets;
        var list = new List<ChannelBindingDto>();
        foreach (var ch in _vm.Channels)
        {
            if (!ch.IsBound)
                continue;
            var dto = new ChannelBindingDto
            {
                Channel = ch.Index,
                ProcessName = ch.ProcessName,
                ExePath = ch.ExePath,
                DisplayName = ch.DisplayName
            };
            if (includeVolumes)
            {
                dto.Volume = ch.Volume;
                dto.Muted = ch.Muted;
            }
            list.Add(dto);
        }
        return list;
    }

    private static ChannelBindingDto CloneBinding(ChannelBindingDto b) => new()
    {
        Channel = b.Channel,
        ProcessName = b.ProcessName,
        ExePath = b.ExePath,
        DisplayName = b.DisplayName,
        Volume = b.Volume,
        Muted = b.Muted
    };

    private void ApplyBindings(IEnumerable<ChannelBindingDto> bindings)
    {
        var restoreVolumes = _vm.Settings.SaveVolumesInPresets;
        for (var i = 0; i < _vm.Channels.Count; i++)
            ClearChannel(i);

        var sessions = _audio.GetSessions();
        foreach (var b in bindings)
        {
            if (b.Channel < 0 || b.Channel >= _vm.Channels.Count)
                continue;
            var live = sessions.FirstOrDefault(s =>
                (!string.IsNullOrEmpty(b.ProcessName) &&
                 string.Equals(s.ProcessName, b.ProcessName, StringComparison.OrdinalIgnoreCase)) ||
                (!string.IsNullOrEmpty(b.ExePath) &&
                 string.Equals(s.ExePath, b.ExePath, StringComparison.OrdinalIgnoreCase)));
            if (live is null)
            {
                if (!string.IsNullOrEmpty(b.ProcessName))
                {
                    _audio.SetChannelBinding(b.Channel, 0, b.ProcessName);
                    _vm.Channels[b.Channel].ProcessName = b.ProcessName;
                    _vm.Channels[b.Channel].ExePath = b.ExePath ?? "";
                    _vm.Channels[b.Channel].DisplayName = string.IsNullOrWhiteSpace(b.DisplayName)
                        ? b.ProcessName
                        : b.DisplayName;
                    _vm.Channels[b.Channel].Icon = IconHelper.GetIcon(b.ExePath, b.ExePath);
                    _vm.Channels[b.Channel].IsBound = true;
                    if (restoreVolumes)
                        ApplyStoredVolume(b.Channel, b);
                }
                continue;
            }
            ApplySessionToChannel(b.Channel, live);
            if (restoreVolumes)
                ApplyStoredVolume(b.Channel, b);
        }
    }

    private void ApplyStoredVolume(int channel, ChannelBindingDto b)
    {
        if (b.Volume is null && b.Muted is null)
            return;

        var vol = Math.Clamp(b.Volume ?? _vm.Channels[channel].Volume, 0f, 1f);
        var muted = b.Muted ?? _vm.Channels[channel].Muted;

        _suppressUiEvents = true;
        _vm.Channels[channel].Volume = vol;
        _vm.Channels[channel].Muted = muted;
        _vm.Channels[channel].NotifyVolumePercent();
        _vm.Channels[channel].NotifyMuteLabel();
        _suppressUiEvents = false;
        _audio.ApplyChannel(channel, vol, muted);
        SendPhysicalIfMapped(channel, vol, muted);
    }

    private void RefreshPresetMatch()
    {
        var current = CaptureBindings();
        var matchId = FindMatchingPresetId(current, compareVolumes: false);
        _vm.Presets.UpdateMatchState(
            current,
            matchId,
            compareVolumes: _vm.Settings.SaveVolumesInPresets);
    }

    private string? FindMatchingPresetId(List<ChannelBindingDto> current, bool compareVolumes)
    {
        foreach (var preset in _vm.Presets.Store.Presets)
        {
            if (BindingsEqual(current, preset.Channels, compareVolumes))
                return preset.Id;
        }
        return null;
    }

    private static bool BindingsEqual(List<ChannelBindingDto> a, List<ChannelBindingDto> b, bool compareVolumes)
    {
        if (a.Count != b.Count)
            return false;
        var mapA = a.ToDictionary(x => x.Channel);
        var mapB = b.ToDictionary(x => x.Channel);
        if (mapA.Count != mapB.Count)
            return false;
        foreach (var (ch, ba) in mapA)
        {
            if (!mapB.TryGetValue(ch, out var bb))
                return false;
            if (!ChannelBindingSame(ba, bb, compareVolumes))
                return false;
        }
        return true;
    }

    private static bool ChannelBindingSame(ChannelBindingDto a, ChannelBindingDto b, bool compareVolumes)
    {
        var exeA = a.ExePath ?? "";
        var exeB = b.ExePath ?? "";
        if (!string.IsNullOrWhiteSpace(exeA) || !string.IsNullOrWhiteSpace(exeB))
        {
            if (!string.Equals(exeA, exeB, StringComparison.OrdinalIgnoreCase))
                return false;
        }
        else if (!string.Equals(a.ProcessName, b.ProcessName, StringComparison.OrdinalIgnoreCase))
        {
            return false;
        }

        if (!compareVolumes)
            return true;

        // Preset/channel was saved without volume payload — don't treat live volumes as a mismatch.
        if (b.Volume is null && b.Muted is null)
            return true;

        if ((a.Muted ?? false) != (b.Muted ?? false))
            return false;
        if (a.Volume is null && b.Volume is null)
            return true;
        if (a.Volume is null || b.Volume is null)
            return false;
        return Math.Abs(a.Volume.Value - b.Volume.Value) < 0.012f;
    }

    private void OnSaveVolumesInPresetsChanged(bool _)
    {
        // Settings are independent of preset dirty state: never recompute dirty from volumes here.
        var current = CaptureBindings();
        var matchId = FindMatchingPresetId(current, compareVolumes: false);
        _vm.Presets.UpdateMatchState(current, matchId, compareVolumes: false);
    }

    private AudioSessionInfo ResolveLiveSession(AudioSessionInfo info)
    {
        foreach (var s in _audio.GetSessions())
        {
            if (s.ProcessId == info.ProcessId)
                return s;
        }
        return info;
    }

    private int FindChannelWithSession(uint processId, string processName, int skip)
    {
        for (var i = 0; i < _vm.Channels.Count; i++)
        {
            if (i == skip || !_vm.Channels[i].IsBound)
                continue;
            var c = _vm.Channels[i];
            if (processId != 0 && c.ProcessId == processId)
                return i;
            if (!string.IsNullOrEmpty(processName) &&
                string.Equals(c.ProcessName, processName, StringComparison.OrdinalIgnoreCase))
                return i;
        }
        return -1;
    }

    private void ClearChannel(int ch)
    {
        _audio.SetChannelBinding(ch, 0, null);
        _vm.Channels[ch].ClearBinding();
    }

    private void ApplySessionToChannel(int ch, AudioSessionInfo live)
    {
        _audio.SetChannelBinding(ch, live.ProcessId, live.ProcessName);
        _vm.Channels[ch].Bind(live);
        if (_audio.TryReadChannel(ch, out var v, out var m))
        {
            _suppressUiEvents = true;
            _vm.Channels[ch].Volume = v;
            _vm.Channels[ch].Muted = m;
            _vm.Channels[ch].NotifyVolumePercent();
            _vm.Channels[ch].NotifyMuteLabel();
            _suppressUiEvents = false;
        }
    }

    private ChannelSnapshot? SnapshotChannel(int ch)
    {
        var c = _vm.Channels[ch];
        if (!c.IsBound)
            return null;
        return new ChannelSnapshot(
            c.ProcessId,
            c.ProcessName,
            c.ExePath,
            c.IconPath,
            c.DisplayName,
            c.Volume,
            c.Muted,
            c.Icon);
    }

    private void RestoreSnapshot(int ch, ChannelSnapshot? snap)
    {
        if (snap is null)
        {
            ClearChannel(ch);
            return;
        }

        var live = ResolveLiveSession(new AudioSessionInfo
        {
            ProcessId = snap.ProcessId,
            ProcessName = snap.ProcessName,
            DisplayName = snap.DisplayName,
            ExePath = snap.ExePath,
            IconPath = snap.IconPath
        });
        ApplySessionToChannel(ch, live);
        _suppressUiEvents = true;
        _vm.Channels[ch].Volume = snap.Volume;
        _vm.Channels[ch].Muted = snap.Muted;
        _suppressUiEvents = false;
        _audio.ApplyChannel(ch, snap.Volume, snap.Muted);
    }

    private void SwapChannels(int a, int b)
    {
        var sa = SnapshotChannel(a);
        var sb = SnapshotChannel(b);
        RestoreSnapshot(a, sb);
        RestoreSnapshot(b, sa);
    }

    private sealed record ChannelSnapshot(
        uint ProcessId,
        string ProcessName,
        string ExePath,
        string IconPath,
        string DisplayName,
        float Volume,
        bool Muted,
        System.Windows.Media.ImageSource? Icon);

    private void OnSliderStepChanged(int step)
    {
        ConsoleFader.RemoteStepPercent = step;
        if (_arduino.IsConnected)
            _arduino.SendVolumeStep(step);
    }

    private void OnArduinoConnectionChanged()
    {
        UpdateConnectionStatus();
        if (_arduino.IsConnected)
        {
            _arduino.SendVolumeStep(_vm.Settings.SliderStepPercent);
            SyncHardwareBindings();
        }
    }

    private void UpdateConnectionStatus()
    {
        _vm.IsConnected = _arduino.IsConnected;
        _vm.PortName = _arduino.PortName ?? "";
        if (_arduino.IsConnected)
        {
            _vm.StatusText = $"Connected  {_arduino.PortName}";
            _vm.TitleText = $"Arduino Mixer | {_arduino.PortName}";
        }
        else
        {
            _vm.StatusText = "Not connected";
            _vm.TitleText = "Arduino Mixer";
        }
        _vm.ActiveChannels = _vm.Channels.Count(c => c.IsBound);
    }

    private bool[] ChannelBoundFlags() => _vm.Channels.Select(c => c.IsBound).ToArray();

    private void ApplyDefaultBindings(bool sync)
    {
        foreach (var (logical, physical) in _bindings.ApplyDefaults())
            SetBinding(logical, physical, sync: false);
        if (sync)
            SyncHardwareBindings();
        RefreshAssignLabels();
    }

    private void ClearModelPhysical(int logical)
    {
        if (logical == MixerConstants.LogicalMaster)
        {
            _vm.Master.SetPhysical(-1, 0);
            _vm.Master.NotifyAssign();
        }
        else if (logical >= 0 && logical < _vm.Channels.Count)
        {
            var ch = _vm.Channels[logical];
            ch.SetPhysical(-1, 0);
            ch.NotifyAssign();
        }
    }

    private void AssignModelPhysical(int logical, int physical)
    {
        var led = physical >= 0 && physical < _physLed.Length ? _physLed[physical] : 0;
        if (logical == MixerConstants.LogicalMaster)
        {
            _vm.Master.SetPhysical(physical, led);
            _vm.Master.NotifyAssign();
        }
        else if (logical >= 0 && logical < _vm.Channels.Count)
        {
            var ch = _vm.Channels[logical];
            ch.SetPhysical(physical, led);
            ch.NotifyAssign();
        }
    }

    private void SetBinding(int logical, int physical, bool sync = true)
    {
        var (oldAtPhys, oldPhysForLogical) = _bindings.Set(logical, physical);
        if (oldAtPhys >= 0)
            ClearModelPhysical(oldAtPhys);
        if (oldPhysForLogical >= 0 && oldPhysForLogical != physical)
            ClearModelPhysical(logical);
        AssignModelPhysical(logical, physical);
        _arduino.SendBinding(physical, _bindings.EffectiveHwBinding(physical, ChannelBoundFlags()));
        if (sync)
            SyncHardwareBindings();
        RefreshAssignLabels();
    }

    private void SyncHardwareBindings()
    {
        _arduino.SendVolumeStep(_vm.Settings.SliderStepPercent);
        var bound = ChannelBoundFlags();
        for (var phys = 0; phys < MixerConstants.NumPhysical; phys++)
            _arduino.SendBinding(phys, _bindings.EffectiveHwBinding(phys, bound));

        foreach (var ch in _vm.Channels)
        {
            if (ch.PhysicalSlider >= 0 && ch.IsBound)
                _arduino.SendChannel(ch.PhysicalSlider, ch.Volume, ch.Muted);
        }

        if (_vm.Master.PhysicalSlider >= 0)
            _arduino.SendChannel(_vm.Master.PhysicalSlider, _vm.Master.Volume, _vm.Master.Muted);
    }

    private void RefreshAssignLabels()
    {
        _vm.Master.AssignActive = _vm.AssignTarget == MixerConstants.LogicalMaster;
        _vm.Master.NotifyAssign();
        foreach (var ch in _vm.Channels)
        {
            ch.AssignActive = _vm.AssignTarget == ch.Index;
            ch.NotifyAssign();
        }
    }

    private void RefreshSessionsAndVolumes()
    {
        _audio.Refresh();
        RebuildSessionOptions(force: false);

        if (!_vm.Master.IsDragging &&
            _vm.Master.PhysicalSlider < 0 &&
            _audio.TryReadMaster(out var mv, out var mm))
        {
            _suppressUiEvents = true;
            _vm.Master.Volume = mv;
            if (!MonitoringActive)
                _vm.Master.Muted = mm;
            _suppressUiEvents = false;
        }
        else if (!_vm.Master.IsDragging &&
                 _vm.Master.PhysicalSlider >= 0 &&
                 !MonitoringActive &&
                 !IsHwMuteIgnored(_vm.Master.PhysicalSlider) &&
                 _audio.TryReadMaster(out _, out var mmOnly))
        {
            _suppressUiEvents = true;
            _vm.Master.Muted = mmOnly;
            _suppressUiEvents = false;
        }

        foreach (var ch in _vm.Channels)
        {
            if (!ch.IsBound || ch.IsDragging)
                continue;

            // Hardware-mapped channels: volume comes from Arduino; don't fight it with WASAPI polls.
            if (ch.PhysicalSlider >= 0)
            {
                if (!MonitoringActive &&
                    !IsHwMuteIgnored(ch.PhysicalSlider) &&
                    _audio.TryReadChannel(ch.Index, out _, out var mOnly))
                {
                    _suppressUiEvents = true;
                    ch.Muted = mOnly;
                    ch.NotifyMuteLabel();
                    _suppressUiEvents = false;
                }
                continue;
            }

            if (_audio.TryReadChannel(ch.Index, out var v, out var m))
            {
                _suppressUiEvents = true;
                ch.Volume = v;
                if (!MonitoringActive)
                    ch.Muted = m;
                ch.NotifyVolumePercent();
                ch.NotifyMuteLabel();
                _suppressUiEvents = false;
            }
        }

        UpdateConnectionStatus();
    }

    private void UpdateMeters()
    {
        var masterPeak = _audio.ReadMasterPeak();
        var (ml, mp) = MeterBallistics.Step(_vm.Master.Meter, _vm.Master.MeterPeak, masterPeak);
        _vm.Master.Meter = ml;
        _vm.Master.MeterPeak = mp;

        foreach (var ch in _vm.Channels)
        {
            if (!ch.IsBound)
            {
                ch.Meter = 0;
                ch.MeterPeak = 0;
                continue;
            }
            var peak = _audio.ReadChannelPeak(ch.Index);
            (ml, mp) = MeterBallistics.Step(ch.Meter, ch.MeterPeak, peak);
            ch.Meter = ml;
            ch.MeterPeak = mp;
        }
    }

    private void OnArduinoVolume(int phys, int pct)
    {
        _dispatcher.Invoke(() =>
        {
            var logical = _bindings.LogicalFromPhysical(phys);
            var vol = Math.Clamp(pct / 100f, 0f, 1f);
            if (logical == MixerConstants.LogicalMaster)
            {
                _suppressUiEvents = true;
                _vm.Master.Volume = vol;
                _suppressUiEvents = false;
                _audio.ApplyMaster(vol, _vm.Master.Muted);
            }
            else if (logical >= 0 && logical < _vm.Channels.Count)
            {
                var c = _vm.Channels[logical];
                _suppressUiEvents = true;
                c.Volume = vol;
                c.NotifyVolumePercent();
                _suppressUiEvents = false;
                _audio.ApplyChannel(logical, vol, c.Muted);
                if (_vm.Settings.SaveVolumesInPresets)
                    RefreshPresetMatch();
            }
        });
    }

    private void OnArduinoMute(int phys, int mutedFlag)
    {
        _dispatcher.Invoke(() =>
        {
            var logical = _bindings.LogicalFromPhysical(phys);
            var muted = mutedFlag != 0;
            var monitoring = IsMonitoringFromLeds();

            if (ShouldIgnoreHwMute(phys, logical))
            {
                // Spurious mute during UI fader activity — push our state back to the board.
                RejectHwMute(phys, logical);
                return;
            }

            if (logical == MixerConstants.LogicalMaster)
            {
                if (monitoring)
                    return;
                _suppressUiEvents = true;
                _vm.Master.Muted = muted;
                _suppressUiEvents = false;
                _audio.ApplyMaster(_vm.Master.Volume, muted);
            }
            else if (logical >= 0 && logical < _vm.Channels.Count)
            {
                var c = _vm.Channels[logical];
                _audio.ApplyChannel(logical, c.Volume, muted);
                if (!monitoring)
                {
                    _suppressUiEvents = true;
                    c.Muted = muted;
                    c.NotifyMuteLabel();
                    _suppressUiEvents = false;
                    if (_vm.Settings.SaveVolumesInPresets)
                        RefreshPresetMatch();
                }
            }
        });
    }

    private bool IsHwMuteIgnored(int phys)
        => phys >= 0 && phys < _ignoreHwMuteUntilMs.Length &&
           Environment.TickCount64 < _ignoreHwMuteUntilMs[phys];

    private bool ShouldIgnoreHwMute(int phys, int logical)
    {
        if (IsHwMuteIgnored(phys))
            return true;
        if (logical == MixerConstants.LogicalMaster)
            return _vm.Master.IsDragging;
        if (logical >= 0 && logical < _vm.Channels.Count)
            return _vm.Channels[logical].IsDragging;
        return false;
    }

    private void RejectHwMute(int phys, int logical)
    {
        float vol;
        bool muted;
        if (logical == MixerConstants.LogicalMaster)
        {
            vol = _vm.Master.Volume;
            muted = _vm.Master.Muted;
        }
        else if (logical >= 0 && logical < _vm.Channels.Count)
        {
            var c = _vm.Channels[logical];
            vol = c.Volume;
            muted = c.Muted;
        }
        else
            return;

        _ignoreHwMuteUntilMs[phys] = Environment.TickCount64 + HwMuteIgnoreMs;
        _lastHwVolumeSendMs[phys] = Environment.TickCount64;
        _pendingHwVolume[phys] = null;
        _arduino.SendChannel(phys, vol, muted);
    }

    private void ArmHwMuteIgnore(int phys)
    {
        if (phys >= 0 && phys < _ignoreHwMuteUntilMs.Length)
            _ignoreHwMuteUntilMs[phys] = Environment.TickCount64 + HwMuteIgnoreMs;
    }

    private void SendPhysicalIfMapped(int logical, float volume, bool muted)
    {
        var phys = _bindings.PhysicalFromLogical(logical);
        if (phys < 0)
            return;

        ArmHwMuteIgnore(phys);
        var now = Environment.TickCount64;
        if (now - _lastHwVolumeSendMs[phys] < HwVolumeMinIntervalMs)
        {
            _pendingHwVolume[phys] = volume;
            _pendingHwMute[phys] = muted;
            return;
        }

        _lastHwVolumeSendMs[phys] = now;
        _pendingHwVolume[phys] = null;
        _arduino.SendChannel(phys, volume, muted);
    }

    private void FlushPhysicalVolume(int logical, float volume, bool muted)
    {
        var phys = _bindings.PhysicalFromLogical(logical);
        if (phys < 0)
            return;

        ArmHwMuteIgnore(phys);
        _lastHwVolumeSendMs[phys] = Environment.TickCount64;
        _pendingHwVolume[phys] = null;
        _arduino.SendChannel(phys, volume, muted);
    }

    private void OnArduinoAssign(int phys)
    {
        _dispatcher.Invoke(() =>
        {
            if (_vm.AssignTarget < 0)
                return;
            SetBinding(_vm.AssignTarget, phys);
            _vm.AssignTarget = -1;
            _arduino.SendAssign(false);
            RefreshAssignLabels();
        });
    }

    private void OnArduinoLed(int[] states)
    {
        _dispatcher.Invoke(() =>
        {
            if (states.Length < _physLed.Length)
                return;
            Array.Copy(states, _physLed, _physLed.Length);

            for (var phys = 0; phys < MixerConstants.NumPhysical; phys++)
            {
                var logical = _bindings.LogicalFromPhysical(phys);
                if (logical == MixerConstants.LogicalMaster)
                    _vm.Master.SetPhysical(phys, states[phys]);
                else if (logical >= 0 && logical < _vm.Channels.Count)
                    _vm.Channels[logical].SetPhysical(phys, states[phys]);
            }

            ApplyMonitoringVisuals();
        });
    }

    private bool IsMonitoringFromLeds() => _physLed.Any(st => st == MixerConstants.LedCyan);

    private void ApplyMonitoringVisuals()
    {
        var monitoringActive = IsMonitoringFromLeds();
        _vm.MonitoringActive = monitoringActive;
        _vm.Master.ForceGreenLed = monitoringActive;

        if (monitoringActive && _vm.Master.Muted)
        {
            _vm.Master.Muted = false;
            _audio.ApplyMaster(_vm.Master.Volume, false);
        }

        foreach (var ch in _vm.Channels)
            ch.SetMonitoring(false, false);

        for (var phys = 0; phys < MixerConstants.NumPhysical; phys++)
        {
            var logical = _bindings.LogicalFromPhysical(phys);
            if (logical < 0 || logical >= _vm.Channels.Count)
                continue;
            var led = _physLed[phys];
            if (led == MixerConstants.LedCyan)
                _vm.Channels[logical].SetMonitoring(true, false);
            else if (monitoringActive && (led == MixerConstants.LedRed || led == MixerConstants.LedMonitorDim))
                _vm.Channels[logical].SetMonitoring(false, true);
        }

        if (_wasMonitoring && !monitoringActive)
        {
            foreach (var ch in _vm.Channels)
            {
                if (!ch.IsBound)
                    continue;
                if (_audio.TryReadChannel(ch.Index, out _, out var m))
                {
                    ch.Muted = m;
                    ch.NotifyMuteLabel();
                }
            }
        }

        _wasMonitoring = monitoringActive;
    }
}
