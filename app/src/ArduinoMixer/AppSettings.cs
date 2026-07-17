using System.IO;
using System.Text.Json;

namespace ArduinoMixer;

public sealed class ChannelBindingDto
{
    public int Channel { get; set; }
    public string ProcessName { get; set; } = "";
    public string ExePath { get; set; } = "";
    public string DisplayName { get; set; } = "";
    /// <summary>Optional; stored when "save volumes in presets" is enabled.</summary>
    public float? Volume { get; set; }
    public bool? Muted { get; set; }
}

public sealed class BindingPresetDto
{
    public string Id { get; set; } = Guid.NewGuid().ToString("N");
    public string Name { get; set; } = "";
    public List<ChannelBindingDto> Channels { get; set; } = new();
}

public sealed class AppSettings
{
    private static readonly JsonSerializerOptions JsonOptions = new() { WriteIndented = true };
    private static readonly string SettingsDir = Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
        "ArduinoMixer");
    private static readonly string SettingsPath = Path.Combine(SettingsDir, "settings.json");

    public int SliderStepPercent { get; set; } = 1;
    public bool SaveVolumesInPresets { get; set; }
    public List<ChannelBindingDto> LastBindings { get; set; } = new();
    public List<BindingPresetDto> Presets { get; set; } = new();
    public string? ActivePresetId { get; set; }

    public static AppSettings Load()
    {
        try
        {
            if (File.Exists(SettingsPath))
            {
                var json = File.ReadAllText(SettingsPath);
                var loaded = JsonSerializer.Deserialize<AppSettings>(json);
                if (loaded is not null)
                {
                    loaded.SliderStepPercent = ClampStep(loaded.SliderStepPercent);
                    loaded.LastBindings ??= new();
                    loaded.Presets ??= new();
                    return loaded;
                }
            }
        }
        catch
        {
            // defaults
        }

        return new AppSettings();
    }

    public void Save()
    {
        try
        {
            SliderStepPercent = ClampStep(SliderStepPercent);
            LastBindings ??= new();
            Presets ??= new();
            Directory.CreateDirectory(SettingsDir);
            File.WriteAllText(SettingsPath, JsonSerializer.Serialize(this, JsonOptions));
        }
        catch
        {
            // ignore persist errors
        }
    }

    public static int ClampStep(int step) => Math.Clamp(step, 1, 10);
}
