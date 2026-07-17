using System.Collections.ObjectModel;
using System.Windows.Media;
using ArduinoMixer.Helpers;
using ArduinoMixer.Models;
using ArduinoMixer.Services;

namespace ArduinoMixer.ViewModels;

public sealed class ChannelViewModel : ObservableObject
{
    private float _volume = 0.75f;
    private float _meter;
    private float _meterPeak;
    private bool _muted;
    private bool _isBound;
    private bool _isDragging;
    private bool _monitoring;
    private bool _monitorDim;
    private int _physicalSlider = -1;
    private int _physLed;
    private string _displayName = "Select application...";
    private string _processName = "";
    private string _exePath = "";
    private string _iconPath = "";
    private uint _processId;
    private ImageSource? _icon;

    public int Index { get; }
    public string Title => $"CH {Index + 1}";

    public ChannelViewModel(int index) => Index = index;

    public float Volume
    {
        get => _volume;
        set
        {
            if (SetField(ref _volume, Math.Clamp(value, 0f, 1f)))
                OnPropertyChanged(nameof(VolumePercent));
        }
    }

    public int VolumePercent => (int)Math.Round(Volume * 100);

    public float Meter
    {
        get => _meter;
        set => SetField(ref _meter, value);
    }

    public float MeterPeak
    {
        get => _meterPeak;
        set => SetField(ref _meterPeak, value);
    }

    public bool Muted
    {
        get => _muted;
        set
        {
            if (SetField(ref _muted, value))
            {
                OnPropertyChanged(nameof(MuteLabel));
                OnPropertyChanged(nameof(MuteIndication));
                OnPropertyChanged(nameof(DisplayLed));
                OnPropertyChanged(nameof(MuteRowAccent));
            }
        }
    }

    public bool IsBound
    {
        get => _isBound;
        set
        {
            if (SetField(ref _isBound, value))
            {
                OnPropertyChanged(nameof(DisplayLed));
                OnPropertyChanged(nameof(MuteIndication));
            }
        }
    }

    public bool IsDragging
    {
        get => _isDragging;
        set => SetField(ref _isDragging, value);
    }

    public bool Monitoring
    {
        get => _monitoring;
        set
        {
            if (SetField(ref _monitoring, value))
            {
                OnPropertyChanged(nameof(MuteLabel));
                OnPropertyChanged(nameof(MuteIndication));
                OnPropertyChanged(nameof(DisplayLed));
                OnPropertyChanged(nameof(MuteRowAccent));
                OnPropertyChanged(nameof(ModuleBorderAccent));
            }
        }
    }

    public bool MonitorDim
    {
        get => _monitorDim;
        set
        {
            if (SetField(ref _monitorDim, value))
            {
                OnPropertyChanged(nameof(MuteLabel));
                OnPropertyChanged(nameof(MuteIndication));
                OnPropertyChanged(nameof(DisplayLed));
                OnPropertyChanged(nameof(MuteRowAccent));
            }
        }
    }

    public int PhysicalSlider
    {
        get => _physicalSlider;
        set
        {
            if (SetField(ref _physicalSlider, value))
            {
                OnPropertyChanged(nameof(AssignLabel));
                OnPropertyChanged(nameof(AssignButtonText));
                OnPropertyChanged(nameof(DisplayLed));
            }
        }
    }

    public int DisplayLed
    {
        get
        {
            if (PhysicalSlider < 0 || !IsBound)
                return MixerConstants.LedOrange;
            if (Monitoring)
                return MixerConstants.LedCyan;
            if (MonitorDim)
                return _physLed is MixerConstants.LedRed or MixerConstants.LedMonitorDim
                    ? _physLed
                    : MixerConstants.LedRed;
            if (_physLed is MixerConstants.LedOff or MixerConstants.LedOrange)
                return MixerConstants.LedGreen;
            return _physLed;
        }
    }

    public void SetPhysical(int slider, int led)
    {
        var sliderChanged = _physicalSlider != slider;
        var ledChanged = _physLed != led;
        _physicalSlider = slider;
        _physLed = led;
        if (sliderChanged)
        {
            OnPropertyChanged(nameof(PhysicalSlider));
            OnPropertyChanged(nameof(AssignLabel));
            OnPropertyChanged(nameof(AssignButtonText));
        }
        if (sliderChanged || ledChanged)
            OnPropertyChanged(nameof(DisplayLed));
    }

    private bool _assignActive;
    public bool AssignActive
    {
        get => _assignActive;
        set
        {
            if (SetField(ref _assignActive, value))
                OnPropertyChanged(nameof(AssignButtonText));
        }
    }

    public string AssignButtonText =>
        AssignActive ? "Press hardware slider..." : AssignLabel;

    public string DisplayName
    {
        get => _displayName;
        set => SetField(ref _displayName, value);
    }

    public string ProcessName
    {
        get => _processName;
        set => SetField(ref _processName, value);
    }

    public string ExePath
    {
        get => _exePath;
        set => SetField(ref _exePath, value);
    }

    public string IconPath
    {
        get => _iconPath;
        set => SetField(ref _iconPath, value);
    }

    public uint ProcessId
    {
        get => _processId;
        set => SetField(ref _processId, value);
    }

    public ImageSource? Icon
    {
        get => _icon;
        set => SetField(ref _icon, value);
    }

    public string MuteLabel
    {
        get
        {
            if (!IsBound)
                return "MUTE";
            if (Monitoring)
                return "MON";
            if (MonitorDim)
                return "SOLO";
            return Muted ? "MUTED" : "MUTE";
        }
    }

    public bool MuteIndication => IsBound && Muted && !Monitoring && !MonitorDim;

    public bool MuteRowAccent => Monitoring || MonitorDim || MuteIndication;

    public bool ModuleBorderAccent => Monitoring;

    public string AssignLabel => PhysicalSlider >= 0 ? $"Slider {PhysicalSlider + 1}" : "Assign";

    public void NotifyVolumePercent() => OnPropertyChanged(nameof(VolumePercent));
    public void NotifyMuteLabel()
    {
        OnPropertyChanged(nameof(MuteLabel));
        OnPropertyChanged(nameof(MuteIndication));
        OnPropertyChanged(nameof(DisplayLed));
        OnPropertyChanged(nameof(MuteRowAccent));
    }

    public void NotifyAssign()
    {
        OnPropertyChanged(nameof(AssignLabel));
        OnPropertyChanged(nameof(AssignButtonText));
        OnPropertyChanged(nameof(PhysicalSlider));
        OnPropertyChanged(nameof(DisplayLed));
    }

    public void SetMonitoring(bool active, bool dim)
    {
        Monitoring = active;
        MonitorDim = dim;
    }

    public void ClearBinding()
    {
        ProcessId = 0;
        ProcessName = "";
        ExePath = "";
        IconPath = "";
        Icon = null;
        DisplayName = "Select application...";
        IsBound = false;
        Meter = 0;
        MeterPeak = 0;
        OnPropertyChanged(nameof(DisplayLed));
    }

    public void Bind(AudioSessionInfo session)
    {
        ProcessId = session.ProcessId;
        ProcessName = session.ProcessName;
        ExePath = session.ExePath;
        IconPath = session.IconPath;
        DisplayName = string.IsNullOrWhiteSpace(session.DisplayName) ? session.ProcessName : session.DisplayName;
        Icon = IconHelper.GetIcon(session.IconPath, session.ExePath);
        IsBound = true;
    }
}

public sealed class MasterViewModel : ObservableObject
{
    private float _volume = 0.75f;
    private float _meter;
    private float _meterPeak;
    private bool _muted;
    private bool _isDragging;
    private int _physicalSlider = -1;
    private int _physLed;
    private bool _forceGreenLed;

    public float Volume
    {
        get => _volume;
        set
        {
            if (SetField(ref _volume, Math.Clamp(value, 0f, 1f)))
                OnPropertyChanged(nameof(VolumePercent));
        }
    }

    public int VolumePercent => (int)Math.Round(Volume * 100);

    public float Meter
    {
        get => _meter;
        set => SetField(ref _meter, value);
    }

    public float MeterPeak
    {
        get => _meterPeak;
        set => SetField(ref _meterPeak, value);
    }

    public bool Muted
    {
        get => _muted;
        set
        {
            if (SetField(ref _muted, value))
            {
                OnPropertyChanged(nameof(MuteLabel));
                OnPropertyChanged(nameof(DisplayLed));
            }
        }
    }

    public bool IsDragging
    {
        get => _isDragging;
        set => SetField(ref _isDragging, value);
    }

    public int PhysicalSlider
    {
        get => _physicalSlider;
        set
        {
            if (SetField(ref _physicalSlider, value))
            {
                OnPropertyChanged(nameof(AssignLabel));
                OnPropertyChanged(nameof(AssignButtonText));
                OnPropertyChanged(nameof(DisplayLed));
            }
        }
    }

    /// <summary>When monitoring is active, master LED stays green (Qt MasterModule).</summary>
    public bool ForceGreenLed
    {
        get => _forceGreenLed;
        set
        {
            if (SetField(ref _forceGreenLed, value))
                OnPropertyChanged(nameof(DisplayLed));
        }
    }

    public int DisplayLed
    {
        get
        {
            if (ForceGreenLed)
                return MixerConstants.LedGreen;
            if (PhysicalSlider < 0)
                return MixerConstants.LedOrange;
            if (_physLed is MixerConstants.LedOff or MixerConstants.LedOrange)
                return MixerConstants.LedGreen;
            return _physLed;
        }
    }

    public void SetPhysical(int slider, int led)
    {
        var sliderChanged = _physicalSlider != slider;
        var ledChanged = _physLed != led;
        _physicalSlider = slider;
        _physLed = led;
        if (sliderChanged)
        {
            OnPropertyChanged(nameof(PhysicalSlider));
            OnPropertyChanged(nameof(AssignLabel));
            OnPropertyChanged(nameof(AssignButtonText));
        }
        if (sliderChanged || ledChanged)
            OnPropertyChanged(nameof(DisplayLed));
    }

    private bool _assignActive;
    public bool AssignActive
    {
        get => _assignActive;
        set
        {
            if (SetField(ref _assignActive, value))
                OnPropertyChanged(nameof(AssignButtonText));
        }
    }

    public string MuteLabel => Muted && !ForceGreenLed ? "MUTED" : "MUTE";
    public string AssignLabel => PhysicalSlider >= 0 ? $"Slider {PhysicalSlider + 1}" : "Assign";
    public string AssignButtonText =>
        AssignActive ? "Press hardware slider..." : AssignLabel;

    public void NotifyAssign()
    {
        OnPropertyChanged(nameof(AssignLabel));
        OnPropertyChanged(nameof(AssignButtonText));
        OnPropertyChanged(nameof(PhysicalSlider));
        OnPropertyChanged(nameof(DisplayLed));
        OnPropertyChanged(nameof(MuteLabel));
    }
}

public sealed class SessionOptionViewModel
{
    public string Label { get; init; } = "";
    public AudioSessionInfo? Session { get; init; }
    public ImageSource? Icon { get; init; }
    public bool IsNone => Session is null;
}

public sealed class MainViewModel : ObservableObject
{
    private string _statusText = "Not connected";
    private string _titleText = "Arduino Mixer";
    private string _portName = "";
    private bool _isConnected;
    private bool _monitoringActive;
    private int _activeChannels;
    private int _assignTarget = -1;

    public MasterViewModel Master { get; } = new();
    public ObservableCollection<ChannelViewModel> Channels { get; } = new();
    public ObservableCollection<SessionOptionViewModel> SessionOptions { get; } = new();
    public MainViewModel()
    {
        var store = AppSettings.Load();
        Settings = new SettingsViewModel(store);
        Presets = new PresetsViewModel(store);
        for (var i = 0; i < BindingMap.NumChannels; i++)
            Channels.Add(new ChannelViewModel(i));
    }

    public SettingsViewModel Settings { get; }
    public PresetsViewModel Presets { get; }
    public string Version => MixerConstants.AppVersion;

    public string StatusText
    {
        get => _statusText;
        set => SetField(ref _statusText, value);
    }

    public string TitleText
    {
        get => _titleText;
        set => SetField(ref _titleText, value);
    }

    public string PortName
    {
        get => _portName;
        set => SetField(ref _portName, value);
    }

    public bool IsConnected
    {
        get => _isConnected;
        set => SetField(ref _isConnected, value);
    }

    public bool MonitoringActive
    {
        get => _monitoringActive;
        set
        {
            if (SetField(ref _monitoringActive, value))
                OnPropertyChanged(nameof(MetaLine));
        }
    }

    public int ActiveChannels
    {
        get => _activeChannels;
        set
        {
            if (SetField(ref _activeChannels, value))
                OnPropertyChanged(nameof(ActiveLine));
        }
    }

    public int AssignTarget
    {
        get => _assignTarget;
        set
        {
            if (SetField(ref _assignTarget, value))
            {
                OnPropertyChanged(nameof(MasterAssignLabel));
                OnPropertyChanged(nameof(IsAssigningMaster));
            }
        }
    }

    public bool IsAssigningMaster => AssignTarget == BindingMap.LogicalMaster;

    public string MasterAssignLabel =>
        AssignTarget == BindingMap.LogicalMaster
            ? "Press hardware slider..."
            : Master.AssignLabel;

    public string MetaLine => MonitoringActive
        ? $"v{Version}  |  MONITORING"
        : $"v{Version}  |  Audio Engine";

    public string ActiveLine => $"{ActiveChannels} Channels Active";

    public string ChannelAssignLabel(ChannelViewModel ch)
        => AssignTarget == ch.Index ? "Press hardware slider..." : ch.AssignLabel;
}

public sealed class SettingsViewModel : ObservableObject
{
    private readonly AppSettings _store;
    private int _sliderStepPercent;
    private bool _saveVolumesInPresets;

    public SettingsViewModel(AppSettings store)
    {
        _store = store;
        _sliderStepPercent = AppSettings.ClampStep(store.SliderStepPercent);
        _saveVolumesInPresets = store.SaveVolumesInPresets;
    }

    /// <summary>Hardware volume quantize step in percent (1–10).</summary>
    public int SliderStepPercent
    {
        get => _sliderStepPercent;
        set
        {
            var clamped = AppSettings.ClampStep(value);
            if (!SetField(ref _sliderStepPercent, clamped))
                return;
            _store.SliderStepPercent = clamped;
            _store.Save();
            StepChanged?.Invoke(clamped);
            OnPropertyChanged(nameof(SliderStepLabel));
        }
    }

    public string SliderStepLabel => $"{SliderStepPercent}%";

    /// <summary>When true, presets store and restore per-channel volume/mute.</summary>
    public bool SaveVolumesInPresets
    {
        get => _saveVolumesInPresets;
        set
        {
            if (!SetField(ref _saveVolumesInPresets, value))
                return;
            _store.SaveVolumesInPresets = value;
            _store.Save();
            SaveVolumesInPresetsChanged?.Invoke(value);
        }
    }

    public event Action<int>? StepChanged;
    public event Action<bool>? SaveVolumesInPresetsChanged;
}
