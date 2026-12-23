# Build and package SudekiFix into dist\SudekiFix-<version>.zip
param([string]$Version = "0.14.2")
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
& (Join-Path $PSScriptRoot 'build.ps1')
$stage = Join-Path $root "build\package"
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Force -Path $stage | Out-Null
Copy-Item -Recurse (Join-Path $root 'dist_template\*') $stage
Copy-Item (Join-Path $root 'build\dinput8.dll') $stage
New-Item -ItemType Directory -Force -Path (Join-Path $stage 'SudekiFix\include') | Out-Null
Copy-Item (Join-Path $root 'include\sudekifix_api.h') (Join-Path $stage 'SudekiFix\include')
Copy-Item (Join-Path $root 'LICENSE') $stage -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force -Path (Join-Path $root 'dist') | Out-Null
$zip = Join-Path $root "dist\SudekiFix-$Version.zip"
if (Test-Path $zip) { Remove-Item $zip }
Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip
Get-FileHash -Algorithm SHA256 $zip | ForEach-Object { "$($_.Hash.ToLower())  $(Split-Path -Leaf $zip)" }
