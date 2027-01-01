using ArenaPrototype.MapCompatibility.Tribes.Wire;

// Disposable practice cache. Keep the two clocks in the demo timeline.
// Server positions can lag local inputs. Never synthesize keys from motion.
static class Guide
{
    public static void Write(string path, Run run, List<double[]> track,
                             HashSet<uint> spawns, TribesRecording rec)
    {
        var poses = track.Where(p => p[0] >= run.Start && p[0] <= run.End && ((int)p[6] & 16) == 0)
                         .GroupBy(p => p[0]).Select(g => g.Last()).ToArray();
        if (poses.Length < 2)
            throw new InvalidDataException("A guide needs two distinct position timestamps. Choose a longer playable range.");
        if (poses.Length > 1_000_000 || poses.Any(p => !float.IsFinite((float)p[1]) ||
            !float.IsFinite((float)p[2]) || !float.IsFinite((float)p[3])))
            throw new InvalidDataException("Guide has too many positions or a nonfinite coordinate");
        var changes = new List<(uint Ms, uint Buttons)>();
        uint previous = 0;
        foreach (var m in rec.Moves.Where(m => m.TimeMs >= run.Start && m.TimeMs <= run.End).OrderBy(m => m.TimeMs))
        {
            uint buttons = (m.Jet != 0 ? 1u : 0) | (m.Jump != 0 ? 2u : 0) |
                           (m.Crouch != 0 ? 4u : 0) | (m.Trigger != 0 ? 8u : 0);
            if (previous != buttons) changes.Add((m.TimeMs-run.Start, buttons));
            previous = buttons;
        }
        if (changes.Count > 1_000_000) throw new InvalidDataException("Too many button changes for a guide");
        using var writer = new BinaryWriter(File.Create(path));
        writer.Write("T1G1"u8);
        writer.Write(run.End-run.Start);
        writer.Write(run.Grab.HasValue ? run.Grab.Value-run.Start : uint.MaxValue);
        writer.Write(poses.Length);
        writer.Write(changes.Count);
        for (int i = 0; i < poses.Length; ++i)
        {
            var p = poses[i];
            writer.Write((uint)p[0]-run.Start);
            for (int k = 1; k <= 3; k++) writer.Write((float)p[k]);
            bool jump = i > 0 && (spawns.Contains((uint)p[0]) || Runs.Restore(poses[i-1],p));
            writer.Write(jump ? 1 : 0);
        }
        foreach (var c in changes) { writer.Write(c.Ms); writer.Write(c.Buttons); }
    }
}
