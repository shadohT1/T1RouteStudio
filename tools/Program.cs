using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;
using ArenaPrototype.MapCompatibility.Tribes.Wire;

record Entry(string demo, string credit, uint start_ms, string map, string player, string flag,
             string outcome, bool from_stand, JsonElement approach);
record Saved(string Id, string Source, string Credit, string Player, string Format,
             Run Run, bool? FromStand, uint ClipStart, uint ClipEnd, int Moves, int Actions, int Packets,
             bool PracticeOnly = false, uint JoinMs = 0);

static class Program
{
    static int Main(string[] args)
    {
        try
        {
            switch (args)
            {
                case ["playlist", var manifest, var script, .. var flags] when flags is [] or ["--guides-only"]:
                    var saved = JsonSerializer.Deserialize<List<Saved>>(File.ReadAllBytes(manifest));
                    Require(saved.Count > 0 && saved.Select((r,i) => r.Id == $"route{i+1:D4}").All(x => x),
                        "Expected a sequential T1Router manifest");
                    var playlist = Playlist(saved, guidesOnly: flags.Length != 0);
                    using (var fileOut = new FileStream(script, FileMode.CreateNew))
                        fileOut.Write(Encoding.ASCII.GetBytes(playlist));
                    break;
                case ["library", var catalog, var recordings, var output]:
                    var rows = JsonSerializer.Deserialize<Entry[]>(File.ReadAllBytes(catalog));
                    var files = Directory.GetFiles(recordings, "*.rec")
                        .ToLookup(f => Path.GetFileNameWithoutExtension(f).Trim(), StringComparer.OrdinalIgnoreCase);
                    var sources = rows.GroupBy(r => r.demo).Select(g =>
                    {
                        var found = files[g.Key.Trim()].ToArray();
                        Require(found.Length == 1, $"Expected one recording for {g.Key}, found {found.Length}");
                        return new Source(found[0], g.First().credit, g.ToArray(), []);
                    }).ToList();
                    Export(sources, output);
                    break;
                case ["demo", var file, var credit, var dir]:
                    Export([new(file, credit, null, [])], dir);
                    break;
                case ["range", var input, var name, var start, var end, var dest, .. var options]:
                    var team = options switch {
                        [] => (int?)null,
                        ["--team", var value] => ParseTeam(value),
                        _ => throw new InvalidDataException("Expected --team BE or --team DS")
                    };
                    Export([new(input, name, null, [(uint.Parse(start), uint.Parse(end))], team)], dest);
                    break;
                case ["marks", var markers, var author, var target, .. var markerOptions]:
                    Require(markers.EndsWith(".rec.t1marks", StringComparison.OrdinalIgnoreCase), "Expected a .rec.t1marks sidecar");
                    string master = null;
                    int? markerTeam = null;
                    for (int i = 0; i < markerOptions.Length; i += 2)
                    {
                        Require(i+1 < markerOptions.Length, $"Missing value for {markerOptions[i]}");
                        if (markerOptions[i] == "--master" && master == null) master = markerOptions[i+1];
                        else if (markerOptions[i] == "--team" && markerTeam == null) markerTeam = ParseTeam(markerOptions[i+1]);
                        else throw new InvalidDataException($"Unknown or duplicate option {markerOptions[i]}");
                    }
                    var ranges = File.ReadLines(markers).Select(line =>
                    {
                        var pair = line.Split('\t');
                        Require(pair.Length == 2, "Bad marker pair");
                        return (Start: uint.Parse(pair[0]), End: uint.Parse(pair[1]));
                    }).ToList();
                    Require(ranges.Count > 0, "No completed runs");
                    uint previousEnd = 0;
                    foreach (var pair in ranges)
                    {
                        Require(pair.Start >= previousEnd && pair.Start < pair.End, "Marker ranges must be ordered and non-overlapping");
                        previousEnd = pair.End;
                    }
                    string original = markers[..^8];
                    if (master != null)
                    {
                        Require(master.EndsWith(".rec", StringComparison.OrdinalIgnoreCase) && File.Exists(master),
                            "Specify an existing .rec file with --master");
                        // Older markers contain only two clocks. Never select a recording by filename similarity.
                        if (!Path.GetFullPath(original).Equals(Path.GetFullPath(master), StringComparison.OrdinalIgnoreCase))
                        {
                            Require(!File.Exists(original), "The original recording still exists. Omit --master to use it.");
                            Console.Error.WriteLine($"Using the specified master {master}. Marker times alone cannot confirm its identity.");
                        }
                    }
                    else Require(File.Exists(original), $"Missing {original}. If renamed, specify --master path-to-recording.rec");
                    Export([new(master ?? original, author, null, ranges, markerTeam)], target);
                    break;
                default:
                    Console.Error.WriteLine("""
                        Router library routes.json Recordings output
                        Router demo file.rec "credit" output
                        Router range file.rec "credit" start_ms end_ms output [--team BE|DS]
                        Router marks file.rec.t1marks "credit" output [--master renamed.rec] [--team BE|DS]
                        Router playlist output/routes.json new-script.cs [--guides-only]
                        """);
                    return 2;
            }
            return 0;
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine(ex.Message);
            return 1;
        }
    }

    record Source(string Path, string Credit, Entry[] Rows, List<(uint Start,uint End)> Ranges, int? Team = null);

    static int ParseTeam(string value) => value.ToUpperInvariant() switch {
        "BE" => 0, "DS" => 1, _ => throw new InvalidDataException("Expected --team BE or --team DS")
    };

    static void Require(bool ok, string message)
    {
        if (!ok) throw new InvalidDataException(message);
    }

    static TribesRecording Parse(byte[] bytes)
    {
        var rec = TribesRecording.Parse(bytes);
        Require(!rec.Truncated && rec.Damage.Count == 0 && rec.Packets.Count > 0, "Incomplete or damaged recording");
        Require(rec.VersionMajor == 1 && (rec.VersionMinor <= 2 || rec.HasModernHeader), "Unsupported recording version");
        return rec;
    }

    static DemoIndex Decode(byte[] bytes)
    {
        var d = DemoIndex.Read(bytes);
        Require(d.Decoded == d.Packets && d.Warning == null, d.Warning ?? "Partial world decode");
        return d;
    }

    static void Export(List<Source> sources, string output)
    {
        Require(!Directory.Exists(output) && !File.Exists(output), "Choose a new output directory");
        string temp = Path.GetFullPath(output) + ".partial";
        Require(!Directory.Exists(temp), $"Check unfinished output at {temp}");
        var saved = new List<Saved>();
        foreach (var source in sources)
        {
            Console.WriteLine(Path.GetFileName(source.Path));
            Require(!string.IsNullOrWhiteSpace(source.Credit), "Missing credit");
            byte[] bytes = File.ReadAllBytes(source.Path);
            var rec = Parse(bytes);
            var d = Decode(bytes);
            var track = Runs.Track(d, out var spawns);
            var runs = source.Ranges.Count == 0 ? Runs.Discover(d, track, spawns).ToList() : [];
            IEnumerable<(Run Run, Entry Row)> selected;
            if (source.Rows != null)
                selected = source.Rows.Select(row =>
                {
                    var run = runs.SingleOrDefault(r => r.Grab == row.start_ms);
                    Require(run != null && run.Outcome == row.outcome && run.Mission == row.map &&
                        run.Flag == row.flag && d.Info.Recorder == row.player, $"Catalog mismatch at {row.start_ms} ms");
                    if (row.approach.ValueKind == JsonValueKind.Null)
                        run = run with { Start = row.start_ms, Origin = "grab" };
                    else
                    {
                        double seconds = row.approach.GetProperty("secs").GetDouble();
                        Require(Math.Abs((row.start_ms-run.Start)/1000.0 - seconds) <= 0.051,
                            $"Approach mismatch at {row.start_ms} ms");
                    }
                    return (run, row);
                });
            else if (source.Ranges.Count > 0)
                selected = source.Ranges.Select(pair =>
                {
                    var mission = d.Info.Missions.LastOrDefault(m => m.Ms <= pair.Start);
                    Require(mission != null && pair.Start < pair.End && pair.End <= d.Duration &&
                        !d.Info.Missions.Any(m => m.Ms > pair.Start && m.Ms <= pair.End), "Range must lie inside one mission");
                    int? team = Runs.ManualTeam(d, (int)rec.ManagerId, pair.Start, pair.End, source.Team);
                    if (team == null)
                        Console.Error.WriteLine($"Unknown team at {pair.Start} ms. Hidden during live play. Supply --team BE or --team DS if known.");
                    return (new Run(pair.Start, null, pair.End, mission.Name, "manual", "", "manual", team), (Entry)null);
                });
            else selected = runs.Select(run => (run, (Entry)null));

            foreach (var (run, row) in selected)
            {
                string id = $"route{saved.Count+1:D4}";
                try
                {
                    // Retain earlier picks and drops in the manifest without changing the numbered
                    // route's defining grab or sharing an inferred credit between overlapping runs.
                    var earlier = runs.Where(r => r.Grab >= run.Start && r.End <= run.Grab && r.Grab < run.Grab)
                        .Select(r => new FlagCarry(r.Grab.Value, r.End, r.Flag, r.Outcome)).ToArray();
                    var annotated = earlier.Length == 0 ? run : run with { EarlierCarries = earlier };
                    var (clip, info) = Cut(bytes, rec, d, annotated, id, Path.GetFileName(source.Path),
                        row?.credit ?? source.Credit, row?.from_stand);
                    string folder = Directory.CreateDirectory(Path.Combine(temp, "recordings", "T1Router")).FullName;
                    Guide.Write(Path.Combine(folder, id + ".guide"), run, track, spawns, rec);
                    File.WriteAllBytes(Path.Combine(folder, id + ".rec"), clip);
                    saved.Add(info);
                }
                catch (Exception e) { throw new InvalidDataException($"{id} at {run.Start} ms: {e.Message}", e); }
            }
        }
        Require(saved.Count > 0, "No complete runs found. Use range for a manual cut.");
        File.WriteAllText(Path.Combine(temp, "routes.json"), JsonSerializer.Serialize(saved, new JsonSerializerOptions { WriteIndented = true }));
        string config = Directory.CreateDirectory(Path.Combine(temp,"config")).FullName;
        File.WriteAllText(Path.Combine(config,"T1Routes.cs"), Playlist(saved), Encoding.ASCII);
        Directory.Move(temp, output);
        Console.WriteLine($"{saved.Count} verified routes, {saved.Sum(x => x.Moves)} moves. " +
            string.Join(", ", saved.GroupBy(x => x.Run.Outcome).Select(g => $"{g.Key} {g.Count()}")));
    }

    static (byte[], Saved) Cut(byte[] bytes, TribesRecording original, DemoIndex d, Run run, string id,
                                string source, string credit, bool? stand)
    {
        // Start on a packet before the first wanted input. Studio cuts in file order,
        // so a move stamped at the grab can precede the packet at the same time.
        uint lead = run.Start > 256 ? run.Start - 256 : 0;
        uint first = original.Packets.LastOrDefault(p => p.TimeMs <= lead).TimeMs;
        uint last = Math.Min(d.Duration, run.End + 500);
        byte[] clip = TribesRecordingCut.Clip(bytes, first, last);
        var cut = Parse(clip);
        Require(cut.Packets.All(p => p.Data.Length <= 1500), "Packet too large for classic playback");
        var decoded = Decode(clip);
        Require(decoded.Info.Missions.Any(m => m.Name == run.Mission), "Wrong mission after cut");
        if (run.Grab.HasValue)
        {
            Require(decoded.Marks.Any(m => m.Ms == run.Grab.Value-first && m.Kind == "Message" &&
                m.Text?.StartsWith($"You took the {run.Flag} flag!") == true), "Missing grab after cut");
            Require(decoded.Marks.Any(m => m.Ms == run.End-first && (run.Outcome switch
            {
                "capture" => m.Pov && m.Kind == "Capture",
                "died" => m.Pov && m.Kind == "Death",
                _ => m.Text?.StartsWith("You dropped") == true
            })), "Missing outcome after cut");
        }
        // Compare original move AND action bytes in order, including same-time records.
        var expected = original.Records.Where(r => bytes[r.Offset+4] == 1 &&
            BitConverter.ToUInt32(bytes,r.Offset) >= run.Start && BitConverter.ToUInt32(bytes,r.Offset) <= run.End).ToArray();
        var actual = cut.Records.Where(r => clip[r.Offset+4] == 1 &&
            BitConverter.ToUInt32(clip,r.Offset) >= run.Start-first && BitConverter.ToUInt32(clip,r.Offset) <= run.End-first).ToArray();
        Require(expected.Length > 0 && expected.Length == actual.Length, "Missing input records");
        for (int i = 0; i < actual.Length; i++)
        {
            var a = expected[i]; var b = actual[i];
            Require(BitConverter.ToUInt32(bytes,a.Offset)-first == BitConverter.ToUInt32(clip,b.Offset) &&
                bytes.AsSpan(a.Offset+4,a.End-a.Offset-4).SequenceEqual(clip.AsSpan(b.Offset+4,b.End-b.Offset-4)),
                "Input mismatch");
        }
        uint end = Math.Max(cut.Packets[^1].TimeMs, cut.Moves.LastOrDefault().TimeMs);
        return (clip, new(id, source, credit, d.Info.Recorder, d.Version, run, stand, first, first+end,
            cut.Moves.Count, cut.Actions, cut.Packets.Count));
    }

    static string Playlist(List<Saved> saved, bool guidesOnly = false)
    {
        // Only allow simple printable labels in script. Original names live in JSON.
        static string Label(string s) => Regex.Replace(s ?? "", @"[^A-Za-z0-9 ._()\[\]-]", "_");
        var script = new StringBuilder();
        script.AppendLine("$T1R::session++;");
        script.AppendLine("$T1R::playlist++;");
        script.AppendLine("if (isFunction(\"T1RResetRows\")) T1RResetRows();");
        script.AppendLine($"$T1R::count = {saved.Count};");
        var rows = new StringBuilder();
        // Older catalogs lack EarlierCarries. Match overlapping cuts of the
        // same life even if the playlist was sorted in a different order.
        var firstGrab = saved.Where(r => r.Run.Grab.HasValue)
            .GroupBy(r => (r.Source, r.Run.Mission, r.Run.Start, r.Run.Flag))
            .ToDictionary(g => g.Key, g => g.Min(r => r.Run.Grab.Value));
        int n = 0;
        foreach (var r in saved)
        {
            int team = r.Run.Flag switch {
                "Blood Eagle" => 1, "Diamond Sword" => 0,
                _ when r.Run.Team is 0 or 1 => r.Run.Team.Value, _ => -1
            };
            string side = team == 1 ? "DS" : team == 0 ? "BE" : "";
            // Keep the source for grouping re-grabs, but omit it from shared guides.
            string format = guidesOnly ? "guide" : Label(r.Format);
            string source = guidesOnly ? "" : Label(r.Source);
            string label = $"{Label(r.Run.Mission)} {side} | Recorder: {Label(r.Player)} | Catalog: {Label(r.Credit)} | {Label(r.Run.Outcome)} | {r.Run.End-r.Run.Start} ms | {format}";
            script.AppendLine($"$T1R::label[{++n}] = \"{label}\";");
            if (!guidesOnly) script.AppendLine($"$T1R::file[{n}] = \"recordings/T1Router/route{n:D4}.rec\";");
            script.AppendLine($"$T1R::map[{n}] = \"{Label(r.Run.Mission)}\";");
            script.AppendLine($"$T1R::team[{n}] = {team};");
            if (!guidesOnly)
            {
                script.AppendLine($"$T1R::xt[{n}] = {(r.Format == "1.2" ? 1 : 0)};");
                script.AppendLine($"$T1R::modern[{n}] = {(r.Format == "1.50" ? 1 : 0)};");
                script.AppendLine($"$T1R::grab[{n}] = {(r.Run.Grab.HasValue ? (long)r.Run.Grab.Value-r.ClipStart : -1)};");
                script.AppendLine($"$T1R::lead[{n}] = {r.Run.Start-r.ClipStart};");
            }
            bool repeat = r.Run.Grab is uint grab && (r.Run.EarlierCarries?.Length > 0 ||
                firstGrab[(r.Source, r.Run.Mission, r.Run.Start, r.Run.Flag)] < grab);
            string reason = repeat ? "Re-grab" : r.FromStand == false ? "Loose flag" :
                r.PracticeOnly ? "Practice clip" : "";
            int spawn = r.Run.Origin == "spawn" && reason == "" ? 1 : 0;
            Require(r.JoinMs == 0 || (spawn == 1 && r.Run.Grab > (long)r.Run.Start + r.JoinMs),
                $"Expected a join before the grab on a ranked route for {r.Id}");
            string extra = reason == "" && r.JoinMs == 0 ? "" : $", \"{reason}\", {r.JoinMs}";
            rows.AppendLine($"   T1RRow({n}, $T1R::map[{n}], $T1R::team[{n}], \"{Label(r.Credit)}\", \"{Label(r.Run.Outcome)}\", {r.Run.End-r.Run.Start}, \"{format}\", \"{Label(r.Player)}\", \"{source}\", {spawn}{extra});");
        }
        script.AppendLine("""
            function T1RBrowser(%id) {
               if (!isFunction("T1RPanel")) { echo("Browser requires the classic T1Router plugin."); return; }
               %team = -1;
               if (!$PlayingDemo && isObject(2048)) %team = Client::getTeam(getManagerId());
               if (!T1RPanel(%id, $ServerMission, %team)) return;
               if (!isFunction("T1RWorld") || T1RWorld($ServerMission, %team)) T1RRows();
            }
            function T1RRows() {
            """);
        script.Append(rows).AppendLine("}");
        script.AppendLine("""
            function T1RList(%match) {
               %team = -1;
               if (!$PlayingDemo && isObject(2048)) %team = Client::getTeam(getManagerId());
               for (%i = 1; %i <= $T1R::count; %i++)
                  if ((%team < 0 || %team == $T1R::team[%i]) &&
                      (%match == "" || String::findSubStr($T1R::label[%i], %match) != -1))
                     echo(%i @ "  " @ $T1R::label[%i]);
            }
            """);
        if (guidesOnly) script.AppendLine("""
            function T1RPlay(%i, %xt) { echo("This library contains guides only."); }
            function T1RGrab(%lead) { echo("Seeking requires a demo."); }
            """);
        else script.AppendLine("""
            function T1RPlay(%i, %xt) {
               if ($PlayingDemo || isObject(2048)) { echo("Disconnect first."); return; }
               if (%i < 1 || %i > $T1R::count || !isFile($T1R::file[%i])) { echo("Missing route."); return; }
               if ($T1R::xt[%i] && (!%xt || isFunction("getDemoTime"))) { echo("Requires TribesXT. On XT use T1RPlay(id, true)."); return; }
               if ($T1R::modern[%i] && !isFunction("getDemoTime")) { echo("Requires Modern 1.50."); return; }
               echo($T1R::label[%i]);
               $PlayingDemo = true;
               playDemo($T1R::file[%i]);
               // The local demo stream is replaced on disconnect, other playback or a backwards seek.
               // Tag that instance so a later demo cannot inherit an earlier playlist selection.
               if (isFunction("getDemoTime") && isObject(2048)) {
                  %stream = 2048;
                  %stream.t1rPlaylist = $T1R::playlist;
                  %stream.t1rRoute = %i;
               }
               cursorOn(MainWindow);
               GuiLoadContentCtrl(MainWindow, "gui/Loading.gui");
               renderCanvas(MainWindow);
            }
            function T1RGrab(%lead) {
               if (!isFunction("getDemoTime")) { echo("Seeking requires Modern 1.50."); return; }
               %stream = 2048;
               if (!$PlayingDemo || getDemoTime() < 0 || !isObject(%stream)) {
                  echo("Play a flag route with T1RPlay first."); return;
               }
               %i = %stream.t1rRoute;
               if (%stream.t1rPlaylist != $T1R::playlist || %i < 1 || %i > $T1R::count || $T1R::grab[%i] < 0) {
                  echo("Play a flag route with T1RPlay first."); return;
               }
               %target = $T1R::grab[%i] / 1000 - %lead;
               if (%target < 0) %target = 0;
               demoSeek(%target);
            }
            """);
        script.AppendLine("""
            function T1RStop() {
               $T1R::session++;
               if (isFunction("T1RClear")) T1RClear();
            }
            function T1RGuide(%i) {
               if (!isFunction("T1RLoad")) { echo("Guide requires the classic T1Router plugin."); return; }
               if (%i < 1 || %i > $T1R::count) { echo("Choose a valid practice route."); return; }
               if (!T1RCanGuide(%i)) {
                  echo("Practice unchanged. Check the map and side."); return;
               }
               if (isFunction("T1RWorld")) {
                  %team = -1;
                  if (!$PlayingDemo) %team = Client::getTeam(getManagerId());
                  if (T1RWorld($ServerMission, %team)) T1RRows();
               }
            """);
        script.AppendLine(guidesOnly ? "   if (!T1RLoad(%i, 0)) return;" : "   if (!T1RLoad(%i, $T1R::lead[%i])) return;");
        script.AppendLine("""
               $T1R::session++;
               $T1R::current = %i;
               T1RTick($T1R::session);
            }
            function T1RCanGuide(%i) {
            """);
        script.AppendLine(guidesOnly ? "   if ($PlayingDemo) return false;" : "   if ($PlayingDemo) return true;");
        script.AppendLine("""
               if (!isObject(2048) || $T1R::team[%i] < 0) return false;
               return T1RMatch($ServerMission, $T1R::map[%i]) &&
                      Client::getTeam(getManagerId()) == $T1R::team[%i];
            }
            function T1RTick(%session) {
               if (%session != $T1R::session) return;
               %i = $T1R::current;
               if (!T1RCanGuide(%i)) {
                  if (isFunction("T1RStopTimed")) {
                     $T1R::session++;
                     T1RStopTimed();
                  } else T1RStop();
                  echo("Practice stopped. Check the map and side."); return;
               }
               %line = T1RStep();
               if (%line == "") return;
               if (!isFunction("T1RResetRows") || $T1R::bottomPrint) remoteBP(2048, %line, 1);
               schedule("T1RTick(" @ %session @ ");", 0.08);
            }
            if (isFunction("T1RResetRows")) T1RRows();
            """);
        script.AppendLine(guidesOnly ? "echo(\"T1Router guides loaded. T1RList();\");" :
            "echo(\"T1Router loaded. T1RList(); T1RPlay(1);\");");
        return script.ToString();
    }
}
