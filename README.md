# T1RouteStudio

Record and follow ski routes in **Starsiege: Tribes**. The plugin shows the full path from the target ball to the finish. You control the player.

**[Install the 129 routes](#install-the-129-routes)** · [Build the plugin](#build-and-install) · [Record a route](#record-a-route) · [Follow a route](#follow-a-route) · [Import a demo](#import-a-demo) · [Run the tests](#run-the-tests)

**Classic 1.41** requires the 32-bit OpenGL client. You can record and follow personal routes without a demo playlist. **Modern 1.50** supports only the playlist. The seek function still needs a test in this client.

| Default key | Function |
| --- | --- |
| **Alt+R** | Open or close the library. |
| **Period (.)** | Select the next route at your spawn. |
| **Comma (,)** | Select the previous route at your spawn. |
| **Esc** | Close the library. |
| **Alt+G** | Start a recording. |
| **Alt+H** | Save the recording. |

## Install the 129 routes

The [route library](routes) contains **63 Dangerous Crossing**, **58 Stonehenge** and **8 Hildebrand** guides. Use the [Classic 1.41 plugin](#build-and-install) to follow them or start timed practice. You do not need a demo, the importer or the .NET SDK to use these guides.

1. [Download the repository ZIP](https://github.com/shadohT1/T1RouteStudio/archive/refs/heads/main.zip) and extract it. If you cloned the repository, use the `routes` directory in your clone.
2. Close Tribes. Open the directory that contains `Tribes.exe`.
3. If you have a numbered library, move `config\T1Routes.cs` and `Recordings\T1Router` to a backup directory together. Two libraries can use the same route numbers. Keep your settings, binds and `Documents\MyRoutes` files in place.
4. Copy the two items below. Create the destination directories if necessary.

| From the repository | To the game directory |
| --- | --- |
| `routes\config\T1Routes.cs` | `config\T1Routes.cs` |
| `routes\Recordings\T1Router` | `Recordings\T1Router` |

5. Start Tribes. At the main menu, press **Alt+R**. Check that route **#129** appears when you search for it.
6. Spawn on a supported map. Select a route to follow it. To select the fastest setup at each spawn, enable **AUTO-LOAD AT SPAWN**.

**Guide only** means that the library includes the path, flag timing and control cues. **Watch** and replay cues require a matching demo. This download contains no demo recordings. To restore your previous library, close Tribes and replace both items with your backup.

## Build and install

The repository contains source code. You must supply the game, the build tools and the libraries.

### Build the classic plugin

1. Install Visual Studio 2022 with the C++ tools for Win32 and a Windows SDK.
2. Install CMake 3.20 or later.
3. Put [Dear ImGui](https://github.com/ocornut/imgui) and [Microsoft Detours](https://github.com/microsoft/Detours) in one directory.
4. Build Detours for x86.
5. Check that the directory contains these files. The example uses `D:\deps`.

~~~text
D:\deps\
├── imgui\
│   ├── imgui.cpp
│   └── backends\imgui_impl_opengl2.cpp
└── Detours\
    ├── include\detours.h
    └── lib.X86\detours.lib
~~~

6. Open PowerShell in the repository root.
7. Replace `D:/deps` with your directory.
8. Run these commands.

~~~powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A Win32 -DROUTER_DEPS="D:/deps"
cmake --build build --config Release --target T1Router
~~~

The test build used ImGui 1.91.6 WIP and Detours 4.0.1. Keep the licenses for both libraries with the DLL.

### Install the classic plugin

Use a compatible plugin loader and a LastHope client that loads modules at startup. The DLL checks the executable layout before it loads.

1. Close Tribes.
2. Disable any other version of the T1Router plugin.
3. Copy these two files. The destinations are relative to the directory that contains `Tribes.exe`.

| File in the repository | Destination in the game directory |
| --- | --- |
| `build\Release\T1Router.dll` | `plugins\T1Router.dll` |
| `classic\T1Router.acs.cs` | `config\Modules\T1Router.acs.cs` |

4. Start Tribes with the OpenGL renderer.
5. Press **Alt+R**. The route library opens.

T1RouteStudio uses the original T1Router file names. Keep `plugins\T1Router.ini`, `config\T1RouterKey.cs`, `config\T1RouterCycleKeys.cs` and `config\T1RouterRecordKeys.cs` when you update the plugin. Do not install the test DLL or the test launcher.

To change a key, go to **Options → Binds** in the main menu. Select **Route menu**, **Next route**, **Previous route** or a recording command. Assign a key. Close Options to save the change.

## Record a route

1. Join a team and spawn on the map.
2. At the start of the route, press **Alt+G**.
3. Check that **REC** appears on the screen.
4. Ski the route.
5. At the finish, press **Alt+H**.

The plugin saves each recording as a `.t1route` file in `Documents\MyRoutes\<map>`. To open this directory, select **Settings → Open MyRoutes**. Imported demos and guides are in `Recordings\T1Router` in the game directory.

You can also use **Begin**, **Save run** and **Cancel** in the library.

### If the recording stops

Death, a team change or loss of player control can interrupt a recording. Select **Save partial** to keep the moves before the interruption. You need at least two moves. Select **Cancel** to discard the run.

<details>
<summary>Personal route file format</summary>

A `.t1route` file can contain up to 200,000 moves. Each T1M2 record contains the original 32-byte player move and its time. When the engine collects several moves at once, they share one position, damage and ammunition sample. The plugin also reads T1M1 files.

</details>

## Follow a route

1. Spawn on the correct map and team.
2. Press **Alt+R**.
3. Select a route in the list. The library closes and the path appears.
4. Move to the start.
5. Follow the white target ball.

The line and the markers behind the ball disappear as you advance. A turn, a stop or a change of direction does not restore them. To stop guidance, open the library and select **Unload**.

The library shows routes for your team only. **BE** means Blood Eagle. **DS** means Diamond Sword. A team change clears the active route. Dangerous Crossing, Stonehenge and Hildebrand each share routes with their LT version.

| Default color | Meaning |
| --- | --- |
| Teal | Path to the flag |
| Gold | Path with the flag |
| White | Current target |
| Red | Finish |
| Orange | Possible disc jump |

The display shows the distance to the start. If the route has a measured setup, the timer then shows the time to the flag grab. After the grab, it shows the time to the finish. Select **Settings → Estimate time at current speed** to see an estimate to the finish at your current speed.

Use **Settings** to change the colors, line width, marker size and interface scale. Use **Extra markers** to show dots at 40 m intervals and possible disc jumps.

### Load a route at spawn

**AUTO-LOAD AT SPAWN is OFF by default.** Select this button in the library or in **Settings** to change it. The plugin saves the setting in `plugins\T1Router.ini`.

The plugin selects the fastest route for **your spawn**. **Setup** is the time from the first movement to the flag grab. The plugin excludes the wait at spawn. It counts all stops after you start moving. A capture and the total time have no effect on the order. Routes without a measurable approach or a recorded grab come last. For equal setup times, the nearest start comes first.

The library lists the routes for your spawn first. **Following** identifies the active route. **Preview** identifies a selection that is not active. **Total** is the duration of the full recording. The details show the excluded wait if it is at least one second.

The plugin estimates departure from position samples. It usually uses the sample just before the first clear movement. A demo can skip position updates while the player stands still. If the updates resume close to the start after a long pause, the plugin uses the first moving sample. Demo playback, timed practice and flag markers keep their original timestamps.

**Join** means that a route from another spawn passes close to yours. Follow the line from the marked point. The route list compares the full setup times. The details show how much time remains from the join to the grab. The recorded player can already have speed at the join.

You can still select a **Re-grab**, **Loose flag** or **Practice clip** by hand. Automatic loading and the cycle keys skip these clips. For example, a clip with several practice laps does not give a setup time for one attempt.

The plugin compares the recorded start positions with your spawn point. It looks up to 3 m horizontally and 3 m vertically to allow for differences between maps and their LT versions. It groups starts within 1 m horizontally and 3 m vertically of the nearest match. If no start matches, you can still select a route from the team list.

With the library closed, press **period** for the next route or **comma** for the previous route. Both keys work with automatic loading off. If no route is active, either key selects the fastest route. The list repeats at each end. It uses the same spawn point until you respawn, even if you move away.

If you select a route or **Unload**, the plugin keeps your choice until the next spawn. If you switch automatic loading off, the plugin clears only a route that it loaded automatically.

Use **Eligible at spawn** to include or exclude a personal route. The plugin excludes partial routes, routes without a team and demo clips that start mid-run.

### Manage route files

Select **Refresh** after you add or restore files. The plugin checks `MyRoutes` and its subdirectories. It reads old T1Router `.cs` files and supported T1Router or T1Overlay `.txt` files as data.

| Task | Procedure |
| --- | --- |
| Set the team for a text route | At the main menu, select the route. If the team is missing, select **Assign BE** or **Assign DS**. |
| Change a name | Select **Rename**. This changes the personal file name or the display name of a numbered demo. |
| Remove a route | Select **Delete**, then **Move to Trash**. The plugin moves the personal file or the demo and its guide. |
| Restore a route | Move the files from `Trash` to their original locations. Select **Refresh**. |
| Export a personal route | Select **Export legacy .cs**. Keep the original file for accurate input times. |

Text routes use an estimated 250 ms sample interval. They require manual selection by default. Legacy export uses the same interval and estimates velocity. Export requires a complete run with no position resets.

## Import a demo

Use a demo for first-person playback or timed practice. A personal route file alone cannot play a demo.

1. Enable **Record Demo** before you connect.
2. Use **Alt+G** and **Alt+H** to mark each run.
3. Disconnect to complete the recording.
4. Keep the original `.rec` file and its `.rec.t1marks` file together.

**Check a clip before you share it.** A demo can contain player names, chat, server messages and connection data.

### Build the importer

Install the .NET 8 SDK. Put the [T1 Demo Studio source](https://github.com/shadohT1/T1DemoStuff/tree/7fb4e48) in a directory named `T1DemoStuff` beside this repository. For another location, add `-p:StudioRoot="D:\path\to\T1DemoStuff"` to the build command.

~~~powershell
dotnet build tools\Router.csproj -c Release
$tool = '.\tools\bin\Release\net8.0\Router.exe'
~~~

Keep the T1 Demo Studio license and third-party notice with the importer.

### Select the runs

Run one command in the same PowerShell window. Replace the example paths and credit. Use a new output directory for each import.

~~~powershell
# Use the times that you marked in the game.
& $tool marks .\Recordings\practice.rec.t1marks 'My name' out\Marked

# Find flag runs from the English messages in the demo.
& $tool demo .\Recordings\practice.rec 'My name' out\Auto

# Select the interval from 26000 to 50135 ms on the demo clock.
& $tool range .\Recordings\practice.rec 'My name' 26000 50135 out\Manual
~~~

For `marks` and `range`, the importer reads the team from the recorder's events. If the team is unknown, add `--team BE` or `--team DS`. The importer rejects a team change within a run or a team that conflicts with the demo.

If the demo file name changed, add `--master .\Recordings\renamed.rec` to the `marks` command. Check that you selected the correct demo. The times alone cannot identify it.

### Install the demo library

1. Check that the importer reports the expected number of routes. Do not install output from a `.partial` directory.
2. Close Tribes.
3. Back up your current `config\T1Routes.cs` and `Recordings\T1Router` together. Copy `config\T1Routes.cs` from the output directory to the game's `config` directory.
4. Copy `recordings\T1Router` from the same output directory to the game's `recordings` directory.

Keep the numbered files with their playlist. **POV** identifies the player who recorded the demo. **Catalog credit** comes from the import data. You can search by either name, file name, map, title or route number.

### Watch a demo or practice a route

To watch a demo, use the main menu.

1. Open the library.
2. Select a compatible demo.
3. Select **Watch**.
4. During playback, select the same route in the library.
5. Select **Show cues**.

To practice a route, use the same map and team as the recorder.

1. Spawn on the map.
2. Select the demo route in the library.
3. If the library closes, open it again.
4. Select **Timed practice**.

The practice clock starts within four game units of the start. The target shows the recorded position 0.5 seconds ahead. The display shows jet, jump, crouch and trigger inputs. A trigger input does not confirm that the weapon fired.

<details>
<summary>Catalog and playlist commands</summary>

Use `library` to check a catalog of flag grabs against the recordings in one directory. Use `playlist` to make a new script from an existing import without cutting the demos again.

~~~powershell
& $tool library .\catalog\routes.json .\Recordings out\Catalog
& $tool playlist out\Auto\routes.json updated-playlist.cs
& $tool playlist out\Auto\routes.json shared-playlist.cs --guides-only
~~~

To share guides, use `--guides-only`. Review the recorder names and credits in the new script. Rename the script to `T1Routes.cs` and share it with the matching numbered `.guide` files. Keep the manifest and demo files private. The shared script omits the original file names and disables demo playback.

The output manifest uses the original demo times. Subtract `ClipStart` from an event time to find the event in the clip. A new import can include earlier flag carries in the manifest. The path color changes at the selected grab.

### Review a playlist

Check the path and the location of each grab before you add a demo to a spawn list. The importer can find a flag pickup away from the stand. It cannot identify all practice laps or loose flags from messages alone.

In `routes.json`, set these optional fields on the route entry, at the same level as `Id`. Then run `playlist` and install the new script with the updated plugin.

| Field | When to use it |
| --- | --- |
| `"FromStand": false` | The player picked up a loose flag. The playlist marks a later grab in the same recorded approach as **Re-grab** automatically. |
| `"PracticeOnly": true` | The recording includes practice laps or a restart away from spawn. Keep it for manual use. |
| `"JoinMs": 2387` | The path passes another spawn. Replace `2387` with the exact time of a guide sample in milliseconds from `Run.Start`. Choose a sample in the first 3 seconds of movement, before the grab. The plugin checks its position against the current spawn. |

Keep `Run.Start`, `Run.Grab` and the guide file unchanged. A join affects the follow path only at the additional spawn.

</details>

<details>
<summary>Console commands and Modern 1.50</summary>

If the playlist does not load at startup, run `exec("T1Routes.cs");`. Replace `1` with the route number.

| Command | Function |
| --- | --- |
| `T1RList("Stonehenge");` | List matching routes. |
| `T1RPlay(1);` | Play a compatible demo from the main menu. |
| `T1RBrowser(1);` | Open the classic library at the selected route. |
| `T1RNext();` / `T1RPrevious();` | Change routes at your spawn in the classic client. |
| `T1RGuide(1);` | Start practice or show cues in the matching demo. |
| `T1RStop();` | Stop guidance. |
| `T1RBegin();` / `T1RFinish();` / `T1RCancel();` | Start, save or cancel a personal recording. |
| `$T1R::bottomPrint = true;` | Also show the cues at the bottom of the screen. |

Classic playback supports formats 1.0 and 1.1. For format 1.2, use TribesXT and `T1RPlay(1, true);`.

On Modern 1.50, install only the playlist and its recordings. Use the client's **Record Demo** option. Modern cannot play TribesXT recordings. After `T1RPlay(1);`, use `T1RGrab(3);` to go to three seconds before the flag grab. After a backward seek, you may need to select the demo again.

</details>

## Run the tests

Run these commands from the repository root. They do not start Tribes.

~~~powershell
cmake --build build --config Release --target router_check
ctest --test-dir build -C Release --output-on-failure -R "router_(library|regressions|browser|guides)"
~~~

The tests check route files, progress, recording, projection, drawing and menu input. The gameplay tests require a separate noninteractive desktop and local game files. Use a visible client to check path alignment and frame timing.
