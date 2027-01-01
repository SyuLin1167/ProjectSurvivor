# 既存の背景PNGを格子として扱う試験専用のコピー。承認済みの環境素材は加工しない。
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$work = Join-Path $root ('.verification/camp-' + [guid]::NewGuid())
$resources = Join-Path $root 'ProjectName/resources'

foreach ($mode in 'scenes','camp-sheets','camp-failure') {
    $dir = New-Item -ItemType Directory -Path (Join-Path $work $mode) -Force
    Copy-Item (Join-Path $root '.verification/UIInputTests.exe') $dir.FullName
    Copy-Item $resources $dir.FullName -Recurse
    Push-Location $dir.FullName
    try {
        if ($mode -ne 'scenes') {
            $file = 'resources/data/BaseCamp_Animation.json'
            $config = Get-Content $file -Raw -Encoding UTF8 | ConvertFrom-Json
            $folder = New-Item -ItemType Directory -Path 'resources/assets/BaseCamp/Sheets' -Force
            $index = 0
            foreach ($track in $config.tracks.psobject.Properties) {
                $name = $track.Name + '.png'
                $width = if ($track.Value.frames -eq 16) { 160 } else { 80 }
                $sheet = @{
                    file = $name
                    width = $width
                    height = 90
                    x = ($index % 3) * 170
                    y = [int][Math]::Floor($index / 3) * 100
                }
                $track.Value | Add-Member -NotePropertyName sheet -NotePropertyValue $sheet -Force
                if ($mode -ne 'camp-failure' -or $track.Name -ne 'MapLight') {
                    Copy-Item 'resources/assets/BaseCamp/Layers/BaseCamp_Background.png' (Join-Path $folder.FullName $name)
                }
                ++$index
            }
            $config | ConvertTo-Json -Depth 6 | Set-Content $file -Encoding UTF8
        }
        & .\UIInputTests.exe "--$mode"
        if ($LASTEXITCODE) { throw "$mode failed in $dir" }
        Get-Content Log.txt -Tail 4
    }
    finally { Pop-Location }
}
Write-Output $work
