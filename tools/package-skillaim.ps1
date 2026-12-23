# Package the Skill Aim mod into dist\SkillAim-<version>.zip (extract into the game folder).
# Run tools\build.ps1 first.
param([string]$Version = "1.2")
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$stage = Join-Path $root 'build\package-mods\SkillAim'
$mod = Join-Path $stage 'SudekiFix\mods\SkillAim'
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Force -Path $mod, (Join-Path $root 'dist') | Out-Null
Copy-Item (Join-Path $root 'mods\SkillAim\mod.ini'), (Join-Path $root 'build\skill_aim.dll') $mod
$zip = Join-Path $root "dist\SkillAim-$Version.zip"
if (Test-Path $zip) { Remove-Item $zip }
Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip
Get-FileHash -Algorithm SHA256 $zip | ForEach-Object { "$($_.Hash.ToLower())  $(Split-Path -Leaf $zip)" }
