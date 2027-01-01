# T1RouteStudio

Record ski routes, follow them in the world and study first-person demos in **Starsiege: Tribes**. You steer the entire run. The classic plugin draws the path ahead through the finish and removes the section you've travelled. Looking around, stopping and reversing leave that progress intact.

The project keeps the T1Router DLL, script, settings and command names for existing installations. The classic overlay targets one supported **32-bit 1.41 OpenGL** client layout. Modern 1.50 support is limited to the generated playback script. This repository contains source only. Bring your own client, dependencies and recordings.

## Quick start for classic

After building and installing the plugin and LastHope module, you can use your own routes without a demo collection.

| Control | Action |
| --- | --- |
| **Alt+R** | Open the library. Press the shortcut again or Escape to close it. |
| **Alt+G** | Begin a run after spawning on a team. |
| **Alt+H** | Save to `Documents\MyRoutes\<map>`. |
| **Options → Binds** | Change Route menu, recording start, save or cancel. Leaving Options saves your choices. |
| **Begin / Save run / Cancel** | Control recording from the library. |

**Auto-load at spawn is OFF by default.** Click **AUTO-LOAD AT SPAWN** under the heading in Library or Settings. The button shows ON or OFF and saves your choice to `plugins\T1Router.ini`. Turning it off clears an automatically loaded path and keeps a manually chosen one. Selecting a route or pressing **Unload** takes priority for the rest of that life.

When enabled, auto-load looks within 10 metres of the spawn. Among starts within 0.75 m of the nearest match, it favours personal routes and then successful captures. Turning it on after spawning can check your current position. Mid-run demo starts, interrupted runs and unassigned routes are excluded. A personal route's **Eligible at spawn** setting controls future matches.

Blood Eagle sees BE routes and Diamond Sword sees DS routes. Changing sides clears the previous guidance. Dangerous Crossing, Stonehenge and Hildebrand each share their library with the corresponding LT map. The main menu shows all maps.

## Using the library

- **Follow** starts when you click a live route. The readout shows distance to the start and then remaining time at the recorded pace. You can choose an estimate at your current speed. Left, Right and Behind help locate an off-screen target.
- **Timed practice** follows a demo's original clock once you come within four units of the start. The HUD shows a half-second target, orientation and recorded jet, jump, crouch and trigger inputs. A trigger cue reports a button press even if the weapon was reloading.
- **Watch** plays a compatible clip from the main menu. Use **Show cues** on the matching route during playback. The recorder's in-game name appears as POV. Catalog credit and the source demo are separate fields. Search by either name, source, map, title or number.
- **Settings** controls UI scale, line thickness, colors, marker size, target pulse and estimated time. Teal marks the approach, gold the carry, white the target and red the finish. Paths remain visible through terrain. Extra markers add dots at fixed 40 m intervals and possible disc jumps in orange. These are estimates from movement, inputs or damage and ammo changes. Projection diagnostics show segment and vertex counts.
- **Refresh** scans MyRoutes and its subfolders. Old T1Router `.cs` files and recognized T1Router or T1Overlay `.txt` files are parsed as data. Text routes use estimated 250 ms spacing and default to manual loading. For a text file missing team metadata, assign BE or DS in the main menu to use it live.
- **Rename** changes a personal filename or the display name of a numbered demo. **Delete** asks for confirmation and moves the personal file or demo pair into Trash under its library. Restore by returning the files to their original locations and refreshing. Settings also provides **Open MyRoutes**.
- **Export legacy .cs** writes a new file beside a complete native run with no restores. It resamples positions at 250 ms and estimates velocities. Keep the native original for input timing.

The panel uses a private pointer driven by Tribes mouse events. It remembers its position across opens. No Windows mouse hook or cursor warp is required.

## Recording fidelity

Personal `.t1route` files work without Record Demo. New T1M2 files retain each 32-byte PlayerMove and move timestamp. If the engine collects several moves together, they share one measured navigation position, damage and ammo observation. The reader also accepts T1M1. Interrupted recordings with at least two moves can be saved as partial runs or cancelled. The limit is 200,000 moves.

For first-person playback, enable **Record Demo** before connecting. Keep the original `.rec` as the master. Completed ranges can also be marked in a `.rec.t1marks` sidecar. Disconnect to finalize the demo before importing. A clip can contain other players, chat, server messages and connection state. Review it before sharing.

## Build and install

Use CMake 3.20 or newer, MSVC 2022 with Win32 support and a Windows SDK. Prepare a dependency directory containing [Dear ImGui](https://github.com/ocornut/imgui) with its OpenGL 2 backend and [Microsoft Detours](https://github.com/microsoft/Detours) built for x86. The tested versions were ImGui 1.91.6 WIP and Detours 4.0.1. Expected paths include `imgui\imgui.cpp`, `Detours\include\detours.h` and `Detours\lib.X86\detours.lib`.

~~~powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A Win32 -DROUTER_DEPS="D:/deps"
cmake --build build --config Release --target T1Router
~~~

Use a classic client with a compatible plugin loader and LastHope module autoloading. Keep dependency licenses with the DLL. The startup guard rejects incompatible executable layouts. Avoid loading another T1Router version alongside it.

| Source | Destination under the client root |
| --- | --- |
| `build\Release\T1Router.dll` | `plugins\T1Router.dll` |
| `classic\T1Router.acs.cs` | `config\Modules\T1Router.acs.cs` |
| Optional importer output `config\T1Routes.cs` | `config\T1Routes.cs` |
| Matching output `recordings\T1Router\` | `recordings\T1Router\` |

Keep your existing `config\T1RouterKey.cs`, `config\T1RouterRecordKeys.cs` and `plugins\T1Router.ini`. The test DLL and isolated launcher are for development only.

## Optional demo importer

Use .NET 8 and the [T1 Demo Studio source](https://github.com/shadohT1/T1DemoStuff/tree/7fb4e48) for the decoder, index and clip writer. Place T1DemoStuff beside this repository or pass `-p:StudioRoot=...` to the build. Keep its license and third-party notice with the tool.

~~~powershell
dotnet build tools\Router.csproj -c Release
$tool = '.\tools\bin\Release\net8.0\Router.exe'
& $tool demo .\Recordings\practice.rec 'My name' out\Auto
& $tool range .\Recordings\practice.rec 'My name' 26000 50135 out\Manual --team BE
& $tool marks .\Recordings\practice.rec.t1marks 'My name' out\Marked
& $tool marks .\Recordings\practice.rec.t1marks 'My name' out\Renamed --master .\Recordings\renamed.rec
& $tool library .\catalog\routes.json .\Recordings out\Catalog
& $tool playlist out\Auto\routes.json updated-playlist.cs
~~~

Each import needs a new output folder. **demo** follows English flag messages from the recorder's perspective. **range** takes milliseconds on the original demo clock. **marks** reads several ranges. Both manual modes derive the side from recorder events when possible. Use `--team BE` or `--team DS` if unknown. Contradictory sides and mid-range team changes are rejected. If the original was renamed, provide the correct `--master` explicitly. Marker times alone cannot identify a recording.

**library** checks an existing grab-time catalog against top-level recordings. **playlist** regenerates a new script from the importer's sequential manifest without recutting clips. Keep the numbered files with the matching playlist. Unsupported decodes and cuts without a usable guide fail. Incomplete exports may leave a `.partial` folder.

The manifest uses original timestamps. Subtract `ClipStart` to locate an event in a cut with playback margins. Fresh imports can annotate earlier flag carries before a re-grab. The overlay still colors the route around its defining grab.

## Console and Modern 1.50

With a generated playlist, run `exec("T1Routes.cs");` if it isn't autoloaded. Substitute your route number in these examples.

- `T1RList("DX");` searches labels. `T1RPlay(1);` plays a compatible recording from the menu. Formats 1.0 and 1.1 support ordinary classic playback. Format 1.2 needs TribesXT and explicit `T1RPlay(1, true);` on that client.
- Classic commands include `T1RBrowser(1);`, `T1RGuide(1);` and `T1RStop();`. To also use the game's bottom print, set `$T1R::bottomPrint = true;`. `T1RBegin();`, `T1RFinish();` and `T1RCancel();` control a personal run.
- Modern 1.50 uses the playlist without the Win32 DLL. `T1RGrab(3);` requests a seek to three seconds before the grab in the selected playback stream. A backwards seek can replace the stream and require a fresh `T1RPlay` selection. Use the client's own Record Demo option. Modern cannot decode TribesXT clips. Modern seeking still needs in-client verification.

## Offline checks

~~~powershell
cmake --build build --config Release --target router_check
ctest --test-dir build -C Release --output-on-failure -R "router_(library|regressions|browser)"
~~~

These checks run without starting Tribes. They exercise the native reader, navigation, lifecycle, move batching, projection, large draw lists and browser input. The reference catalog enables additional guide cases locally. The game smoke scripts need specific external fixtures and a separate noninteractive desktop. Offline checks cannot establish frame timing, GL compatibility or visual alignment.
