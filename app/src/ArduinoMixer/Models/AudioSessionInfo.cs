namespace ArduinoMixer.Models;

public sealed class AudioSessionInfo
{
    public uint ProcessId { get; init; }
    public string ProcessName { get; init; } = "";
    public string DisplayName { get; init; } = "";
    public string ExePath { get; init; } = "";
    public string IconPath { get; init; } = "";
}
