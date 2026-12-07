# Build and run the loadout tests with MSVC. Usage: tests\run.ps1 [before.bin after.bin [loadout number]]
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
. (Join-Path $root 'tools-msvc.ps1')
$out = Join-Path $root 'build'
New-Item -ItemType Directory -Force $out | Out-Null
$extra = ($args | ForEach-Object { if (Test-Path $_) { '"' + (Resolve-Path $_) + '"' } else { $_ } }) -join ' '
Invoke-Msvc $out "cl /nologo /std:c++17 /EHsc /W4 /D_CRT_SECURE_NO_WARNINGS /Fe:test_loadout.exe `"$root\tests\test_loadout.cpp`" `"$root\src\loadout.cpp`""
Invoke-Msvc $out "`"$out\test_loadout.exe`" $extra"
