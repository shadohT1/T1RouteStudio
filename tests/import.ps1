# Run from the project root under coord.ps1 run -Kind cpu after the Release .NET build.
param([string]$Recordings = $env:T1ROUTER_TEST_RECORDINGS,
      [string]$DSDemo = 'ds.rec', [string]$RegrabDemo = 'regrab.rec')
$ErrorActionPreference = 'Stop'
if (!$Recordings) { throw 'Specify the reference recording folder with -Recordings.' }
$tool = (Resolve-Path 'tools\bin\Release\net8.0\Router.exe').Path
$sh = Join-Path $Recordings 'SH_Route.rec'
$ds = Join-Path $Recordings $DSDemo
$regrab = Join-Path $Recordings $RegrabDemo
$build = (Resolve-Path 'build').Path
$scratch = Join-Path $build ("router-import-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $scratch | Out-Null
try {
    $marks = Join-Path $scratch 'original.rec.t1marks'
    [IO.File]::WriteAllText($marks, "6000`t10555`n26000`t37555`n")
    & $tool marks $marks LocalTest "$scratch\missing"
    if ($LASTEXITCODE -ne 1) { throw 'Missing master accepted' }
    & $tool marks $marks LocalTest "$scratch\be" --master $sh
    if ($LASTEXITCODE) { throw 'Explicit master failed' }
    $routes = Get-Content "$scratch\be\routes.json" -Raw | ConvertFrom-Json
    if ($routes.Count -ne 2 -or $routes[0].Run.Start -ne 6000 -or $routes[1].Run.End -ne 37555) {
        throw 'Marked intervals not preserved'
    }
    foreach ($r in $routes) {
        if ($r.Run.Team -ne 0 -or $r.Run.Origin -ne 'manual' -or $r.Source -ne 'SH_Route.rec' -or
            $r.Credit -ne 'LocalTest' -or $r.Player -ne 'Hate' -or
            !(Test-Path -LiteralPath "$scratch\be\recordings\T1Router\$($r.Id).guide")) {
            throw "Bad team, source or guide for $($r.Id)"
        }
    }
    $scriptText = Get-Content "$scratch\be\config\T1Routes.cs" -Raw
    if (!$scriptText.Contains('$T1R::team[1] = 0;') -or !$scriptText.Contains('"SH_Route.rec", 0);')) {
        throw 'BE manual route not filtered or unexpectedly spawn-eligible'
    }
    & $tool playlist "$scratch\be\routes.json" "$scratch\guides.cs" --guides-only
    if ($LASTEXITCODE) { throw 'Guide playlist export failed' }
    $guides = Get-Content "$scratch\guides.cs" -Raw
    if ($guides.Contains('.rec') -or $guides.Contains('playDemo(') -or
        !$guides.Contains('if ($PlayingDemo) return false;') -or
        !$guides.Contains('$T1R::team[1] = 0;') -or !$guides.Contains('"guide", "Hate", "", 0);')) {
        throw 'Guide playlist leaked a demo reference or lost its team or manual flag'
    }
    & $tool range $ds LocalTest 6000 10555 "$scratch\ds"
    if ($LASTEXITCODE -or !(Get-Content "$scratch\ds\config\T1Routes.cs" -Raw).Contains('$T1R::team[1] = 1;')) {
        throw 'DS team not preserved'
    }
    & $tool range $sh LocalTest 6000 10555 "$scratch\wrong" --team DS
    if ($LASTEXITCODE -ne 1) { throw 'Contradictory team accepted' }
    & $tool range $sh LocalTest 6017 6018 "$scratch\short" --team BE
    if ($LASTEXITCODE -ne 1 -or (Test-Path -LiteralPath "$scratch\short")) { throw 'Missing guide published' }
    & $tool demo $regrab LocalTest "$scratch\regrab"
    if ($LASTEXITCODE) { throw 'Re-grab import failed' }
    $routes = Get-Content "$scratch\regrab\routes.json" -Raw | ConvertFrom-Json
    if ($routes.Count -ne 2 -or $routes[1].Run.Grab -ne 59808 -or $routes[1].Run.EarlierCarries[0].Grab -ne 43109) {
        throw 'Re-grab annotation mismatch'
    }
    Write-Output 'Manual side selection, renamed master, missing guide and re-grab checks passed.'
} finally {
    $folder = Get-Item -LiteralPath $scratch
    if ($folder.Parent.FullName -eq $build -and $folder.FullName -eq $scratch -and
        !($folder.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        Remove-Item -LiteralPath $scratch -Recurse -Force
    }
}
