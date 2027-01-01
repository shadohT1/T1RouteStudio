# Only under coord.ps1 run -Kind game with owner approval. No default desktop fallback.
param([switch]$Original, [switch]$Live, [switch]$Binds, [switch]$DX,
      [string]$Update = 'out\T1Router',
      [string]$Source = $env:T1ROUTER_TEST_CLIENT)
$ErrorActionPreference = 'Stop'
if (!$Source -or !(Test-Path -LiteralPath (Join-Path $Source 'Tribes.exe') -PathType Leaf)) {
    throw 'Specify the approved classic client directory with -Source.'
}
$root = Join-Path (Get-Location) 'build\smoke'
if ($Binds -or $DX) {
    $root = Join-Path (Get-Location) 'build\keys'
}
if (!(Test-Path -LiteralPath $root)) {
    foreach ($dir in 'base','config\Server','lt\missions','plugins','recordings\T1Router','temp') {
        New-Item -ItemType Directory -Path (Join-Path $root $dir) | Out-Null
    }
    $loader = if ($Binds -or $DX) { 'ScriptGL.dll' } else { 'rasadhlp.dll' }
    foreach ($file in 'Tribes.exe',$loader,'console.cs','config\defaultClientPrefs.cs',
        'config\defaultConfig.cs','config\Server\serverDefaults.cs') {
        Copy-Item -LiteralPath (Join-Path $source $file) -Destination (Join-Path $root $file)
    }
    foreach ($folder in 'config\Core','base\scripts','base\gui','base\huds') {
        Copy-Item -LiteralPath (Join-Path $source $folder) -Destination (Join-Path $root $folder) -Recurse
    }
    foreach ($vol in 'fonts','scripts','gui','edit','editor','Interface','Shell','ShellCommon','Entities',
        'lushWorld','lushTerrain','lushDML','savanaDML','human1DML','sound','ted') {
        Copy-Item -LiteralPath "$source\base\$vol.zip" -Destination "$root\base"
    }
    Copy-Item -Path "$source\lt\missions\StonehengeLT.*" -Destination "$root\lt\missions"
}
if (!(Test-Path -LiteralPath "$root\base\voices")) {
    New-Item -ItemType Directory -Path "$root\base\voices" | Out-Null
    Copy-Item -Path "$source\base\voices\*.zip" -Destination "$root\base\voices"
    Copy-Item -Path "$source\lt\*.zip" -Destination "$root\lt"
}
# The classic Bullet datablock loads this loose texture, absent from Entities.zip.
if (!(Test-Path -LiteralPath "$root\base\Entities")) {
    New-Item -ItemType Directory -Path "$root\base\Entities" | Out-Null
}
Copy-Item -LiteralPath "$source\base\Entities\tracer.png" -Destination "$root\base\Entities"
if ($Live -or $DX) {
    New-Item -ItemType Directory -Path "$root\serverlogs" -Force | Out-Null
}
$before = @(Get-Content "$root\console.log" -ErrorAction SilentlyContinue).Count
Copy-Item -LiteralPath "$Update\config\T1Routes.cs" -Destination "$root\config"
$count = @(Get-Content "$root\config\T1Routes.cs" | Select-String '^\s*T1RRow\(').Count
if ($Binds -or $DX) {
    New-Item -ItemType Directory -Path "$root\config\Modules" -Force | Out-Null
    Copy-Item -LiteralPath 'tests\clip.cs' -Destination "$root\config\smoke.cs"
    Copy-Item -LiteralPath 'classic\T1Router.acs.cs',"$source\config\Modules\TerrainPicker.acs.cs","$source\config\Modules\SkyPicker.acs.cs" -Destination "$root\config\Modules"
    Copy-Item -LiteralPath 'build\Release\router_key_test.dll' -Destination "$root\plugins"
    Copy-Item -LiteralPath 'out\T1Router\recordings\T1Router\route0001.guide' -Destination "$root\recordings\T1Router"
    if ($DX) {
        New-Item -ItemType Directory -Path "$root\base\missions","$root\MyRoutes" -Force | Out-Null
        $dxCount = 26 + @(Get-ChildItem -LiteralPath "$root\MyRoutes" -Recurse -Filter '*_DS_*.t1route').Count
        $beCount = 20 + @(Get-ChildItem -LiteralPath "$root\MyRoutes" -Recurse -Filter '*_BE_*.t1route').Count
        Copy-Item -Path "$source\base\missions\DangerousCrossing.*" -Destination "$root\base\missions"
        Copy-Item -LiteralPath 'out\T1Router\recordings\T1Router\route0010.guide' -Destination "$root\recordings\T1Router"
        Copy-Item -Path 'out\T1Router\recordings\T1Router\route001[34].guide' -Destination "$root\recordings\T1Router"
        foreach ($id in '0023','0024','0029','0033','0087','0088','0089','0090') {
            Copy-Item -LiteralPath "out\T1Router\recordings\T1Router\route$id.guide" -Destination "$root\recordings\T1Router"
        }
        foreach ($id in 94..99) {
            Copy-Item -LiteralPath "$Update\recordings\T1Router\route00$id.guide" -Destination "$root\recordings\T1Router"
        }
        Copy-Item -LiteralPath 'tests\live.cs' -Destination "$root\config\smoke.cs"
    }
} elseif ($Live) {
    Copy-Item -LiteralPath 'tests\live.cs' -Destination "$root\config\smoke.cs"
    Copy-Item -LiteralPath 'out\T1Router\recordings\T1Router\route0001.guide','out\T1Router\recordings\T1Router\route0010.guide' -Destination "$root\recordings\T1Router"
} else {
    Copy-Item -LiteralPath 'tests\smoke.cs' -Destination "$root\config"
}
Copy-Item -LiteralPath 'build\Release\T1Router.dll' -Destination "$root\plugins"
Copy-Item -LiteralPath 'out\T1Router\recordings\T1Router\route0077.guide' -Destination "$root\recordings\T1Router"
if ($DX) { Copy-Item -LiteralPath 'tests\dx.cs' -Destination "$root\config\autoexec.cs" }
elseif ($Binds) { Copy-Item -LiteralPath 'tests\keys.cs' -Destination "$root\config\autoexec.cs" }
elseif ($Original) { Copy-Item -LiteralPath 'tests\original.cs' -Destination "$root\config\autoexec.cs" }
else { Copy-Item -LiteralPath 'tests\clip.cs' -Destination "$root\config\autoexec.cs" }
$rec = if ($Original) { "$source\Recordings\SH_Route.rec" } else { 'out\T1Router\recordings\T1Router\route0077.rec' }
Copy-Item -LiteralPath $rec -Destination "$root\recordings\T1Router\route0077.rec"
$runner = (Resolve-Path 'build\Release\isolated_smoke.exe').Path
$p = Start-Process -FilePath $runner -WorkingDirectory $root -WindowStyle Hidden -Wait -PassThru -RedirectStandardOutput "$root\runner.log"
Get-Content "$root\runner.log"
$log = Get-Content "$root\console.log" | Select-Object -Skip $before
if ($DX) {
    $log | Select-String 'ROUTER_TEST|syntax error|Unknown command|T1Router|Route saved|Route started|Failed|could not' | Select-Object -Last 38
    if ((Test-Path -LiteralPath "$root\config\T1RouterCycleKeys.cs") -and
        (!($log -match 'ROUTER_TEST keys=customNext customPrevious') -or
         !($log -match 'ROUTER_TEST retired=.*follow=99 '))) {exit 1}
    if ($p.ExitCode -ne 0 -or ($log -match 'Throw item:') -or
        !($log -match 'ROUTER_TEST automatic=open=0 rows=99 .*team=1 .*follow=0 .*auto=0') -or
        !($log -match 'ROUTER_TEST enabled=open=1 .*follow=10 .*auto=1') -or
        !($log -match "ROUTER_TEST dx=open=1 .*selected=10 .*map=DangerousCrossing team=1 shown=$dxCount ") -or
        !($log -match 'ROUTER_TEST clicked=open=0 .*lines=1256 inView=[1-9].*follow=10 path=[1-9]') -or
        !($log -match 'ROUTER_TEST manual=open=1 .*follow=10 .*auto=0') -or
        !($log -match 'ROUTER_TEST capture=.*moves=[1-9]') -or
        !($log -match 'ROUTER_TEST trimmed=.*follow=10 .*trim=[1-9]\d{3,} dots=[0-3]') -or
        !($log -match 'ROUTER_TEST clear=.*follow=0 path=0') -or
        !($log -match "ROUTER_TEST reload=.*shown=$($dxCount+1) ") -or
        !($log -match "ROUTER_TEST switched=.*team=0 shown=$beCount follow=99 .*setupMs=18554 joinMs=0") -or
        !($log -match 'ROUTER_TEST next=.*follow=98 .*setupMs=19084 joinMs=2387') -or
        !($log -match 'ROUTER_TEST joined=.*lines=[1-9].*follow=98 .*trim=[2-9]\d{3,} .*joinMs=2387') -or
        !($log -match 'ROUTER_TEST otherJoin=.*follow=97 .*setupMs=19212 joinMs=2389') -or
        !($log -match 'ROUTER_TEST firstJoin=.*follow=98 .*joinMs=2387') -or
        !($log -match 'ROUTER_TEST previous=.*follow=99 .*setupMs=18554 joinMs=0') -or
        !($log -match 'ROUTER_TEST wrapBack=.*follow=13 .*setupMs=25794 joinMs=0') -or
        !($log -match 'ROUTER_TEST hurt=.*follow=13 .*moves=[1-9]') -or
        !($log -match 'ROUTER_TEST dead=.*follow=0 .*moves=[1-9]') -or
        !($log -match 'ROUTER_TEST partial=Saved interrupted partial run') -or
        !($log -match 'ROUTER_TEST deadStart=Spawn on a team') -or
        !($log -match 'ROUTER_TEST neighbor=open=0 .*team=0 .*follow=96 .*setupMs=19775') -or
        !($log -match 'ROUTER_TEST only=.*follow=90 ') -or
        !($log -match 'ROUTER_TEST respawn=open=0 .*team=0 .*follow=88 .*setupMs=16952') -or
        !($log -match "ROUTER_TEST wrongSide=.*selected=88 .*team=0 shown=$($beCount+1) follow=88 ") -or
        !($log -match 'ROUTER_TEST disabled=open=1 .*follow=0 .*auto=0') -or
        !($log -match 'ROUTER_TEST first=.*follow=88 .*auto=0') -or
        !($log -match 'ROUTER_TEST second=.*follow=88 ') -or
        !($log -match 'ROUTER_TEST original=.*follow=87 .*auto=0 .*joinMs=0') -or
        !($log -match 'ROUTER_TEST fullStart=.*follow=98 .*setupMs=19084 joinMs=0') -or
        !($log -match 'ROUTER_TEST third=.*follow=97 .*joinMs=0') -or
        !($log -match 'ROUTER_TEST wrap=.*follow=87 ') -or
        !($log -match 'ROUTER_TEST back=.*follow=97 ') -or
        !(Select-String -LiteralPath "$root\plugins\T1Router.ini" -Pattern '^AutoSpawn=0$' -Quiet) -or
        !($log -match 'ROUTER_TEST changed=.*shown=21 follow=0 ')) {exit 1}
    $name = ($log -match 'ROUTER_TEST demo=' | Select-Object -Last 1) -replace '^.*demo=', ''
    if (!$name -or $name -notmatch '^router[0-9]+\.rec$' -or
        @(Get-Content -LiteralPath "$root\recordings\$name.t1marks").Count -ne 1) {
        throw 'Only the completed DX run should have a demo marker'
    }
    $partial = ($log -match 'ROUTER_TEST partial=' | Select-Object -Last 1) -replace '^.*partial run +', ''
    if (!$partial -or $partial -notmatch '^DangerousCrossing_BE_Route[0-9]+\.t1route$') { throw 'Missing partial route' }
    $capture = [IO.File]::ReadAllBytes("$root\MyRoutes\DangerousCrossing\$partial")
    if ([BitConverter]::ToUInt32($capture,108) -ne 2) { throw 'Bad partial or spawn flag' }
    $env:T1ROUTER_MYROUTES="$root\MyRoutes"
    & .\build\Release\router_check.exe build\Release\T1Router.dll --personal
    exit $LASTEXITCODE
}
if ($Binds) {
    $log | Select-String 'ROUTER_KEY|syntax error|Unknown command|T1Router|xLoader' | Select-Object -Last 28
    if ($log -match 'ROUTER_KEY restarted') {
        if (!($log -match 'Executing T1RouterKey.cs\.')) {exit 1}
    } elseif (!($log -match "ROUTER_KEY default=open=1 rows=$count .*vertices=[1-9]") -or
        !($log -match 'ROUTER_KEY closed=open=0') -or !($log -match 'ROUTER_KEY saved=True') -or
        !($log -match 'ROUTER_KEY option=Route menu OptionsGui::actionMap T1RouteMenu.sae') -or
        !($log -match 'ROUTER_KEY option=Next route OptionsGui::actionMap T1RouteCycle.sae') -or
        !($log -match 'ROUTER_KEY option=Previous route OptionsGui::actionMap T1RouteCycle.sae') -or
        !(Test-Path -LiteralPath "$root\config\T1RouterCycleKeys.cs")) {exit 1}
    if ($p.ExitCode -ne 0 -or !($log -match 'ROUTER_KEY retired=open=0') -or
        !($log -match "ROUTER_KEY custom=open=1 rows=$count .*vertices=[1-9]") -or
        !($log -match 'ROUTER_KEY end=open=0')) {exit 1}
    exit 0
}
$log | Select-String -Pattern 'ROUTER_TEST|T1RouterPlugin|Unknown command|Hate|Flushing|cannot load|You took|You captured' | Select-Object -Last 24
if ($Live) {
    if ($p.ExitCode -ne 0 -or !($log -match 'ROUTER_TEST complete') -or
        !($log -match "ROUTER_TEST browser=open=1 rows=$count selected=77 poses=[1-9]\d* vertices=[1-9]") -or
        !($log -match 'ROUTER_TEST rejected=$') -or
        !($log -match 'ROUTER_TEST away=.*Go to start.*Ahead 20.*Right 0') -or
        !($log -match 'ROUTER_TEST turned=.*Ahead 0.*Right 20') -or
        !($log -match 'ROUTER_TEST start=.*Approach') -or
        !($log -match 'ROUTER_TEST world=.*guide=77 lines=[1-9]\d* inView=[1-9]') -or
        !($log -match 'ROUTER_TEST path=.*guide=77 lines=[1-9]') -or
        !($log -match 'ROUTER_TEST stopped=.*guide=0 lines=0') -or
        !($log -match 'ROUTER_TEST retained=.*guide=77 ') -or
        !($log -match 'ROUTER_TEST timedDeath=.*guide=0 lines=0') -or
        @($log -match 'Practice unchanged. Check the map and side').Count -ne 3) { exit 1 }
    $name = ($log -match 'ROUTER_TEST demo=' | Select-Object -Last 1) -replace '^.*demo=', ''
    if (!$name -or $name -notmatch '^router[0-9]+\.rec$') {throw 'Missing test recording'}
    $marks = "$root\recordings\$name.t1marks"
    if (@(Get-Content -LiteralPath $marks).Count -ne 2) { throw 'Expected exactly two marked ranges' }
    Get-Content -LiteralPath $marks
    & .\tools\bin\Release\net8.0\Router.exe marks $marks LocalTest "$root\$name.cuts"
    exit $LASTEXITCODE
}
if (!($log -match 'ROUTER_TEST end of recording')) {exit 1}
if (!$Original -and (!($log -match 'inputs=.*Approach') -or !($log -match 'after grab=.*Carry') -or
    !($log -match "ROUTER_TEST menu=open=1 rows=$count selected=77 poses=[1-9]\d* vertices=[1-9]") -or
    !($log -match 'ROUTER_TEST carry path=open=0 .*guide=77 lines=[1-9]'))) {exit 1}
if ($p.ExitCode -ne 0 -or !($log -match 'ROUTER_TEST done playing=(true|1) mission=StonehengeLT') -or
    !($log -match 'ROUTER_TEST loader=True marker=Spawn in a live game')) { exit 1 }
