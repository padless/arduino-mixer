namespace ArduinoMixer.Services;

/// <summary>Physical slider ↔ logical channel map (matches Qt BindingMap).</summary>
public sealed class BindingMap
{
    public const int NumPhysical = MixerConstants.NumPhysical;
    public const int NumChannels = MixerConstants.NumChannels;
    public const int LogicalMaster = MixerConstants.LogicalMaster;

    private readonly int[] _logicalForPhysical = Enumerable.Repeat(-1, NumPhysical).ToArray();

    public int LogicalFromPhysical(int phys)
        => phys >= 0 && phys < NumPhysical ? _logicalForPhysical[phys] : -1;

    public int PhysicalFromLogical(int logical)
    {
        for (var phys = 0; phys < NumPhysical; phys++)
        {
            if (_logicalForPhysical[phys] == logical)
                return phys;
        }
        return -1;
    }

    public int ClearPhysical(int phys)
    {
        if (phys < 0 || phys >= NumPhysical)
            return -1;
        var old = _logicalForPhysical[phys];
        _logicalForPhysical[phys] = -1;
        return old;
    }

    public int ClearLogical(int logical)
    {
        var phys = PhysicalFromLogical(logical);
        if (phys >= 0)
            _logicalForPhysical[phys] = -1;
        return phys;
    }

    public (int OldAtPhys, int OldPhysForLogical) Set(int logical, int physical)
    {
        var oldAtPhys = ClearPhysical(physical);
        var oldPhysForLogical = ClearLogical(logical);
        _logicalForPhysical[physical] = logical;
        return (oldAtPhys, oldPhysForLogical);
    }

    public int EffectiveHwBinding(int phys, IReadOnlyList<bool> channelBound)
    {
        var logical = LogicalFromPhysical(phys);
        if (logical < 0)
            return -1;
        if (logical == LogicalMaster)
            return LogicalMaster;
        if (logical < NumChannels)
            return channelBound[logical] ? logical : -1;
        return -1;
    }

    public IReadOnlyList<(int Logical, int Physical)> ApplyDefaults()
    {
        Array.Fill(_logicalForPhysical, -1);
        return
        [
            (LogicalMaster, 0),
            (0, 1),
            (1, 2),
        ];
    }
}
