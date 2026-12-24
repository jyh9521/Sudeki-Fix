# Build SudekiFix (x86 dinput8.dll proxy) with MSVC Build Tools.
#   powershell -ExecutionPolicy Bypass -File tools/build.ps1
param([string]$Out = "build")
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$output = [IO.Path]::GetFullPath((Join-Path $root $Out))
New-Item -ItemType Directory -Force -Path $output, (Join-Path $output 'test') | Out-Null
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw "MSVC x86 build tools not found" }
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars32.bat'
$src = "$root\src\main.cpp $root\src\util.cpp $root\src\display.cpp $root\src\mods.cpp $root\src\input.cpp $root\src\menu.cpp $root\src\padicons.cpp $root\src\quit.cpp $root\src\shadows.cpp $root\src\textimages.cpp $root\src\mainloop.cpp $root\src\camera.cpp $root\src\aim.cpp $root\src\recovery.cpp $root\src\screentext.cpp $root\src\subtitles.cpp $root\src\ui.cpp $root\src\brightness.cpp $root\src\modapi.cpp"
$build = @"
@echo off
call "$vcvars" >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /LD /utf-8 /Brepro /DUNICODE /D_UNICODE $src /Fo"$output\\" /link /DEF:"$root\src\dinput8.def" /OUT:"$output\dinput8.dll" /MAP:"$output\dinput8.map" /INCREMENTAL:NO /Brepro user32.lib gdi32.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /utf-8 /Brepro "$root\tests\host.cpp" /Fo"$output\\" /link /OUT:"$output\host.exe" /INCREMENTAL:NO /Brepro
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /utf-8 /Brepro "$root\tests\keymap_test.cpp" /Fo"$output\\" /link /OUT:"$output\keymap_test.exe" /INCREMENTAL:NO /Brepro
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /utf-8 /Brepro /DUNICODE /D_UNICODE "$root\tests\menu_test.cpp" "$root\src\menu.cpp" "$root\src\modapi.cpp" "$root\src\util.cpp" "$root\src\input.cpp" /Fo"$output\test\\" /link /OUT:"$output\menu_test.exe" /INCREMENTAL:NO /Brepro user32.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /utf-8 /Brepro /DUNICODE /D_UNICODE "$root\tests\pad_test.cpp" "$root\src\padicons.cpp" "$root\src\util.cpp" /Fo"$output\test\\" /link /OUT:"$output\pad_test.exe" /INCREMENTAL:NO /Brepro user32.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /utf-8 /Brepro /DUNICODE /D_UNICODE "$root\tests\quit_test.cpp" "$root\src\quit.cpp" "$root\src\util.cpp" /Fo"$output\test\\" /link /OUT:"$output\quit_test.exe" /INCREMENTAL:NO /Brepro user32.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /utf-8 /Brepro /DUNICODE /D_UNICODE "$root\tests\render_test.cpp" "$root\src\shadows.cpp" "$root\src\textimages.cpp" "$root\src\util.cpp" /Fo"$output\test\\" /link /OUT:"$output\render_test.exe" /INCREMENTAL:NO /Brepro user32.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /utf-8 /Brepro /DUNICODE /D_UNICODE "$root\tests\ui_test.cpp" "$root\src\ui.cpp" "$root\src\util.cpp" /Fo"$output\test\\" /link /OUT:"$output\ui_test.exe" /INCREMENTAL:NO /Brepro user32.lib d3d9.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /utf-8 /Brepro /DUNICODE /D_UNICODE "$root\tests\brightness_test.cpp" "$root\src\brightness.cpp" "$root\src\util.cpp" /Fo"$output\test\\" /link /OUT:"$output\brightness_test.exe" /INCREMENTAL:NO /Brepro user32.lib d3d9.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /utf-8 /Brepro /DUNICODE /D_UNICODE "$root\tests\mainloop_test.cpp" "$root\src\mainloop.cpp" "$root\src\util.cpp" /Fo"$output\test\\" /link /OUT:"$output\mainloop_test.exe" /INCREMENTAL:NO /Brepro user32.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /utf-8 /Brepro /DUNICODE /D_UNICODE "$root\tests\camera_test.cpp" "$root\src\camera.cpp" "$root\src\util.cpp" /Fo"$output\test\\" /link /OUT:"$output\camera_test.exe" /INCREMENTAL:NO /Brepro user32.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /utf-8 /Brepro /DUNICODE /D_UNICODE "$root\tests\aim_test.cpp" "$root\src\aim.cpp" "$root\src\util.cpp" /Fo"$output\test\\" /link /OUT:"$output\aim_test.exe" /INCREMENTAL:NO /Brepro user32.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /utf-8 /Brepro /DUNICODE /D_UNICODE "$root\tests\recovery_test.cpp" "$root\src\recovery.cpp" "$root\src\util.cpp" /Fo"$output\test\\" /link /OUT:"$output\recovery_test.exe" /INCREMENTAL:NO /Brepro user32.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /utf-8 /Brepro /DUNICODE /D_UNICODE "$root\tests\subtitles_test.cpp" "$root\src\subtitles.cpp" "$root\src\screentext.cpp" "$root\src\util.cpp" /Fo"$output\test\\" /link /OUT:"$output\subtitles_test.exe" /INCREMENTAL:NO /Brepro user32.lib gdi32.lib d3d9.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /utf-8 /Brepro "$root\tests\baf_test.cpp" /Fo"$output\test\\" /link /OUT:"$output\baf_test.exe" /INCREMENTAL:NO /Brepro
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /LD /utf-8 /Brepro /I"$root\include" "$root\tests\v1_plugin.cpp" /Fo"$output\test\\" /link /OUT:"$output\v1_plugin.dll" /INCREMENTAL:NO /Brepro
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /utf-8 /Brepro /DUNICODE /D_UNICODE "$root\tests\mods_test.cpp" "$root\src\mods.cpp" "$root\src\modapi.cpp" "$root\src\screentext.cpp" "$root\src\util.cpp" "$root\src\input.cpp" /Fo"$output\test\\" /link /OUT:"$output\mods_test.exe" /INCREMENTAL:NO /Brepro user32.lib gdi32.lib d3d9.lib shell32.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /LD /utf-8 /Brepro /I"$root\include" "$root\examples\clock_plugin\clock_plugin.cpp" /Fo"$output\test\\" /link /OUT:"$output\clock_plugin.dll" /INCREMENTAL:NO /Brepro user32.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /LD /utf-8 /Brepro /I"$root\include" "$root\mods\ComboAssist\combo_assist.cpp" /Fo"$output\test\\" /link /OUT:"$output\combo_assist.dll" /INCREMENTAL:NO /Brepro
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /utf-8 /Brepro /I"$root\include" "$root\tests\combo_test.cpp" /Fo"$output\test\\" /link /OUT:"$output\combo_test.exe" /INCREMENTAL:NO /Brepro
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /LD /utf-8 /Brepro /I"$root\include" "$root\mods\SkillAim\skill_aim.cpp" /Fo"$output\test\\" /link /OUT:"$output\skill_aim.dll" /INCREMENTAL:NO /Brepro
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /utf-8 /Brepro /I"$root\include" "$root\tests\skillaim_test.cpp" /Fo"$output\test\\" /link /OUT:"$output\skillaim_test.exe" /INCREMENTAL:NO /Brepro
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /LD /utf-8 /Brepro /I"$root\include" "$root\mods\WalkSpeed\walk_speed.cpp" /Fo"$output\test\\" /link /OUT:"$output\walk_speed.dll" /INCREMENTAL:NO /Brepro
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /utf-8 /Brepro /I"$root\include" "$root\tests\walk_test.cpp" /Fo"$output\test\\" /link /OUT:"$output\walk_test.exe" /INCREMENTAL:NO /Brepro
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /LD /utf-8 /Brepro /I"$root\include" "$root\mods\LockOn\lock_on.cpp" /Fo"$output\test\\" /link /OUT:"$output\lock_on.dll" /INCREMENTAL:NO /Brepro
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /utf-8 /Brepro /I"$root\include" "$root\tests\lockon_test.cpp" /Fo"$output\test\\" /link /OUT:"$output\lockon_test.exe" /INCREMENTAL:NO /Brepro user32.lib d3d9.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /LD /utf-8 /Brepro /I"$root\include" "$root\mods\CompanionSkills\companion_skills.cpp" /Fo"$output\test\\" /link /OUT:"$output\companion_skills.dll" /INCREMENTAL:NO /Brepro
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /utf-8 /Brepro /I"$root\include" "$root\tests\companion_test.cpp" /Fo"$output\test\\" /link /OUT:"$output\companion_test.exe" /INCREMENTAL:NO /Brepro
exit /b %errorlevel%
"@
[IO.File]::WriteAllText((Join-Path $output 'compile.cmd'), $build, [Text.Encoding]::ASCII)
Push-Location $output
try { & $env:ComSpec /d /c (Join-Path $output 'compile.cmd'); if ($LASTEXITCODE -ne 0) { throw "MSVC failed: $LASTEXITCODE" } }
finally { Pop-Location }
Write-Output "BUILD PASS: dinput8.dll + tests (x86); game not launched"
