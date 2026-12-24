# Build two standalone trial trees without editing the source or the installed game.
param(
    [Parameter(Mandatory)][string]$TrialExe,
    [Parameter(Mandatory)][string]$OutputDirectory
)
$ErrorActionPreference = 'Stop'
$exe = (Resolve-Path -LiteralPath $TrialExe).Path
$resources = (Resolve-Path "$PSScriptRoot/../ProjectName/resources").Path
$quest = 'data/Quests/Pilgrim.json'
$baseline = [IO.File]::ReadAllText((Join-Path $resources $quest)) | ConvertFrom-Json
if ($baseline.initialHealth -ne 120 -or $baseline.maxHealth -ne 120) {
    throw 'Expected the E4-02 Pilgrim baseline of 120/120.'
}
if (Test-Path -LiteralPath $OutputDirectory) { throw 'Choose a new output directory.' }
$root = (New-Item -ItemType Directory -Path $OutputDirectory).FullName
foreach ($case in 'A','B') {
    $dir = Join-Path $root $case
    $bin = (New-Item -ItemType Directory -Path "$dir/x64/Release" -Force).FullName
    Copy-Item -LiteralPath $exe -Destination "$bin/project.exe"
    # Execution copies ../../resources at startup. Keep the source separate per case.
    Copy-Item -LiteralPath $resources -Destination "$dir/resources" -Recurse
    if ($case -eq 'B') {
        $file = "$dir/resources/$quest"
        $baseline.initialHealth = 140
        $baseline.maxHealth = 140
        [IO.File]::WriteAllText($file, ($baseline | ConvertTo-Json -Depth 50), [Text.UTF8Encoding]::new($false))
    }
    $launcher = "@echo off`r`ncd /d `"%~dp0$case\x64\Release`"`r`nstart `"`" `"project.exe`"`r`n"
    [IO.File]::WriteAllText("$root/$case.cmd", $launcher, [Text.Encoding]::ASCII)
}
Copy-Item "$PSScriptRoot/../Docs/PhaseE403-04.csv" "$root/feedback.csv"
