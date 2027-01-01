using System.Text.Json.Serialization;

record FlagCarry(uint Grab, uint End, string Flag, string Outcome);
record Run(uint Start, uint? Grab, uint End, string Mission, string Outcome, string Flag, string Origin,
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] int? Team = null,
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] FlagCarry[] EarlierCarries = null);

// Reproduce cut_routes.py's life and restore rules at the original timestamps.
// The rounded durations and quarter-second paths in the catalog are never played.
static class Runs
{
    // Roster events refer to the recorder's own slot at each packet. Final roster and display
    // names alone cannot resolve a team switch, an observer interval or two players with the same name.
    public static int? ManualTeam(DemoIndex d, int recorderSlot, uint start, uint end, int? requested)
    {
        int? team = null;
        foreach (var e in d.Info.Events)
        {
            if (e.Ms > end) break;
            if (e.Client != recorderSlot || e.Type is not ("join" or "team" or "leave")) continue;
            int? next = e.Type != "leave" && e.Team is 0 or 1 ? e.Team : null;
            if (e.Ms > start && (next != team || e.Type != "team"))
                throw new InvalidDataException($"Recorder changed sides or connection at {e.Ms} ms. Choose a range on one team.");
            team = next;
        }
        if (requested.HasValue && team.HasValue && requested != team)
            throw new InvalidDataException($"--team disagrees with the recorded side at {start} ms");
        return team ?? requested;
    }

    static double Distance(double[] a, double[] b)
    {
        double x = a[1]-b[1], y = a[2]-b[2], z = a[3]-b[3];
        return Math.Sqrt(x*x + y*y + z*z);
    }

    public static List<double[]> Track(DemoIndex d, out HashSet<uint> spawns)
    {
        var lives = d.Scene.Actors.Where(a => a.Kind == "Player" && a.Name == d.Info.Recorder && a.Samples.Count > 0)
            .Select(a => a.Samples.OrderBy(s => s[0]).ToList()).OrderBy(l => l[0][0]).ToArray();
        spawns = lives.Select(l => (uint)l[0][0]).ToHashSet();
        var points = new List<double[]>();
        for (int i = 0; i < lives.Length; i++)
            points.AddRange(lives[i].Where(s => i+1 == lives.Length || s[0] < lives[i+1][0][0]));
        return points.Where((p,i) => i == 0 || i+1 == points.Count ||
            Distance(points[i-1], p) <= 30 || Distance(p, points[i+1]) <= 30 ||
            Distance(points[i-1], points[i+1]) >= 30).ToList();
    }

    public static bool Restore(double[] a, double[] b) =>
        Distance(a,b) > Math.Max(30, (b[0]-a[0]) * 0.3);

    public static IEnumerable<Run> Discover(DemoIndex d, List<double[]> track, HashSet<uint> spawns)
    {
        uint after = 0;
        Mark grab = null;
        foreach (var m in d.Marks.OrderBy(m => m.Ms))
        {
            string text = m.Text ?? "";
            if (m.Kind == "Message" && text.StartsWith("You took the ") && text.Contains(" flag!"))
            {
                grab = m;
                continue;
            }
            bool ownEnd = m.Pov && m.Kind is "Death" or "Capture";
            if (!ownEnd && !text.StartsWith("You dropped")) continue;
            uint floor = after;
            if (ownEnd) after = m.Ms;
            if (grab == null) continue;
            uint t = grab.Ms;
            string flag = grab.Text[13..grab.Text.IndexOf(" flag!", StringComparison.Ordinal)];
            grab = null;
            var mission = d.Info.Missions.LastOrDefault(x => x.Ms <= t);
            if (mission == null || d.Info.Missions.Any(x => x.Ms > t && x.Ms <= m.Ms) ||
                track.Count(s => s[0] >= t && s[0] <= m.Ms) < 4) continue;
            var pts = track.Where(s => s[0] >= Math.Max(mission.Ms, floor) && s[0] <= t).ToList();
            int start = 0;
            string origin = "previous";
            for (int i = 0; i < pts.Count; i++)
            {
                if (spawns.Contains((uint)pts[i][0])) (start, origin) = (i, "spawn");
                else if (i > 0 && Restore(pts[i-1], pts[i])) (start, origin) = (i, "restore");
            }
            bool approach = pts.Count - start >= 4;
            yield return new(approach ? (uint)pts[start][0] : t, t, m.Ms, mission.Name,
                m.Kind == "Capture" ? "capture" : m.Kind == "Death" ? "died" : "dropped",
                flag, approach ? origin : "grab");
        }
    }
}
