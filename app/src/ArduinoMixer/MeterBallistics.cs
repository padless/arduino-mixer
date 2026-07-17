namespace ArduinoMixer;

public static class MeterBallistics
{
    public static (float Level, float Peak) Step(float level, float peakHold, float peak)
    {
        if (peak > level)
            level = peak;
        else
            level *= MixerConstants.LevelDecay;

        var hold = peak > peakHold ? peak : peakHold * MixerConstants.PeakDecay;

        if (level < MixerConstants.SilenceThreshold)
            level = 0f;
        if (hold < MixerConstants.SilenceThreshold)
            hold = 0f;

        return (level, hold);
    }

    public static float Gate(float peak)
        => peak < MixerConstants.SilenceThreshold ? 0f : Math.Clamp(peak, 0f, 1f);
}
