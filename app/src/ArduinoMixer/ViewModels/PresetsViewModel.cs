using System.Collections.ObjectModel;
using System.Windows.Media;
using ArduinoMixer.Helpers;

namespace ArduinoMixer.ViewModels;

public sealed class PresetItemViewModel : ObservableObject
{
    private bool _isConfirming;
    private bool _isRemoving;

    public string Id { get; init; } = "";
    public string Name { get; init; } = "";
    public ObservableCollection<ImageSource> Icons { get; } = new();

    public bool HasIcons => Icons.Count > 0;

    public bool IsConfirming
    {
        get => _isConfirming;
        set => SetField(ref _isConfirming, value);
    }

    public bool IsRemoving
    {
        get => _isRemoving;
        set => SetField(ref _isRemoving, value);
    }

    public void ReplaceIcons(IEnumerable<ImageSource> icons)
    {
        Icons.Clear();
        foreach (var icon in icons)
            Icons.Add(icon);
        OnPropertyChanged(nameof(HasIcons));
    }
}

public sealed class PresetsViewModel : ObservableObject
{
    public const int MaxPresetNameLength = 50;

    private readonly AppSettings _store;
    private PresetItemViewModel? _selected;
    private bool _isOpen;
    private bool _isDirty;

    public PresetsViewModel(AppSettings store)
    {
        _store = store;
        ReloadFromStore();
    }

    public ObservableCollection<PresetItemViewModel> Items { get; } = new();

    public PresetItemViewModel? Selected
    {
        get => _selected;
        set
        {
            if (SetField(ref _selected, value))
            {
                _store.ActivePresetId = value?.Id;
                if (value is null)
                    IsDirty = false;
                NotifySelectionVisuals();
            }
        }
    }

    public string DisplayLabel => _selected?.Name ?? " - пресет не выбран -";

    public bool HasSelection => _selected is not null;

    /// <summary>Selected preset whose bindings no longer match current mixer state.</summary>
    public bool IsDirty
    {
        get => _isDirty;
        private set
        {
            if (SetField(ref _isDirty, value))
                NotifySelectionVisuals();
        }
    }

    public bool IsCleanSelection => HasSelection && !IsDirty;

    /// <summary>Save is active when creating a new preset or overwriting a dirty one.</summary>
    public bool CanSavePreset => !HasSelection || IsDirty;

    public bool IsOpen
    {
        get => _isOpen;
        set
        {
            if (!HasPresets)
                value = false;
            SetField(ref _isOpen, value);
        }
    }

    public void ReloadFromStore()
    {
        Items.Clear();
        foreach (var p in _store.Presets.OrderBy(x => x.Name, StringComparer.OrdinalIgnoreCase))
            Items.Add(CreateItem(p));

        if (!string.IsNullOrEmpty(_store.ActivePresetId))
            Selected = Items.FirstOrDefault(i => i.Id == _store.ActivePresetId);
        else
            Selected = null;

        IsDirty = false;

        if (Items.Count == 0)
            IsOpen = false;

        NotifySelectionVisuals();
        OnPropertyChanged(nameof(HasPresets));
    }

    private static PresetItemViewModel CreateItem(BindingPresetDto p)
    {
        var item = new PresetItemViewModel { Id = p.Id, Name = p.Name };
        foreach (var icon in LoadIcons(p))
            item.Icons.Add(icon);
        return item;
    }

    public static IEnumerable<ImageSource> LoadIcons(BindingPresetDto p)
    {
        foreach (var ch in p.Channels.OrderBy(c => c.Channel))
        {
            var icon = IconHelper.GetIcon(null, ch.ExePath)
                       ?? IconHelper.GetIcon(ch.ExePath, ch.ExePath);
            if (icon is not null)
                yield return icon;
        }
    }

    public bool HasPresets => Items.Count > 0;

    public AppSettings Store => _store;

    public void SelectMatching(string? presetId)
    {
        _store.ActivePresetId = presetId;
        Selected = string.IsNullOrEmpty(presetId)
            ? null
            : Items.FirstOrDefault(i => i.Id == presetId);
        IsDirty = false;
        NotifySelectionVisuals();
        _store.Save();
    }

    /// <summary>
    /// Keep the selected preset when bindings diverge; only auto-pick when nothing is selected.
    /// Dirty is computed against the selected preset's stored channels, not "any" matching preset.
    /// </summary>
    public void UpdateMatchState(List<ChannelBindingDto> current, string? matchingPresetId, bool compareVolumes)
    {
        if (_selected is not null)
        {
            var selectedDto = _store.Presets.FirstOrDefault(p => p.Id == _selected.Id);
            IsDirty = selectedDto is null || !MixerBindingsEqual(current, selectedDto.Channels, compareVolumes);
            _store.ActivePresetId = _selected.Id;
            return;
        }

        if (!string.IsNullOrEmpty(matchingPresetId))
        {
            Selected = Items.FirstOrDefault(i => i.Id == matchingPresetId);
            IsDirty = false;
            _store.Save();
        }
    }

    private static bool MixerBindingsEqual(List<ChannelBindingDto> a, List<ChannelBindingDto> b, bool compareVolumes)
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
            var exeA = ba.ExePath ?? "";
            var exeB = bb.ExePath ?? "";
            if (!string.IsNullOrWhiteSpace(exeA) || !string.IsNullOrWhiteSpace(exeB))
            {
                if (!string.Equals(exeA, exeB, StringComparison.OrdinalIgnoreCase))
                    return false;
            }
            else if (!string.Equals(ba.ProcessName, bb.ProcessName, StringComparison.OrdinalIgnoreCase))
            {
                return false;
            }

            if (!compareVolumes)
                continue;

            // Stored preset entry has no volume payload yet.
            if (bb.Volume is null && bb.Muted is null)
                continue;

            if ((ba.Muted ?? false) != (bb.Muted ?? false))
                return false;
            if (ba.Volume is null && bb.Volume is null)
                continue;
            if (ba.Volume is null || bb.Volume is null)
                return false;
            if (Math.Abs(ba.Volume.Value - bb.Volume.Value) >= 0.012f)
                return false;
        }
        return true;
    }

    public void MarkClean()
    {
        IsDirty = false;
    }

    public void RemoveLocal(string id)
    {
        var item = Items.FirstOrDefault(i => i.Id == id);
        if (item is not null)
            Items.Remove(item);
        if (Selected?.Id == id)
            Selected = null;
        if (Items.Count == 0)
            IsOpen = false;
        NotifySelectionVisuals();
        OnPropertyChanged(nameof(HasPresets));
    }

    private void NotifySelectionVisuals()
    {
        OnPropertyChanged(nameof(DisplayLabel));
        OnPropertyChanged(nameof(HasSelection));
        OnPropertyChanged(nameof(IsDirty));
        OnPropertyChanged(nameof(IsCleanSelection));
        OnPropertyChanged(nameof(CanSavePreset));
    }

    public static string ClampPresetName(string name)
    {
        name = name.Trim();
        if (name.Length <= MaxPresetNameLength)
            return name;
        return name[..MaxPresetNameLength].TrimEnd();
    }
}
