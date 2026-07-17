namespace ArduinoMixer;

public static class MixerConstants
{
    public const string AppVersion = "0.4.1";
    public const int NumChannels = 6;
    public const int NumPhysical = 3;
    public const int LogicalMaster = 6;

    public const int LedOff = 0;
    public const int LedOrange = 1;
    public const int LedGreen = 2;
    public const int LedRed = 3;
    public const int LedCyan = 4;
    public const int LedMonitorDim = 5;
    public const int LedPurple = 6;
    public const int LedBlue = 7;

    public const float SilenceThreshold = 0.008f;
    public const float LevelDecay = 0.84f;
    public const float PeakDecay = 0.96f;
}
