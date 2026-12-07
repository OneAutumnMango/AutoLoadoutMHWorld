# Build AutoLoadoutMHWorld.dll with MSVC and package it for Vortex / manual install.
# Usage: .\build.ps1 [-Version 1.0.0]
param([string]$Version = '0.1.0')
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'tools-msvc.ps1')
$root = $PSScriptRoot
$out = Join-Path $root 'build'
New-Item -ItemType Directory -Force $out | Out-Null
$mhSrc = Join-Path $root 'third_party\minhook\src'
$mh = (@('buffer.c', 'hook.c', 'trampoline.c', 'hde\hde64.c') | ForEach-Object { "`"$mhSrc\$_`"" }) -join ' '
Invoke-Msvc $out ("cl /nologo /LD /MT /O2 /std:c++17 /EHsc /W3 /D_CRT_SECURE_NO_WARNINGS /DAL_VERSION=\`"$Version\`" " +
    "/Fe:AutoLoadoutMHWorld.dll `"$root\src\plugin.cpp`" `"$root\src\loadout.cpp`" $mh /link /DYNAMICBASE user32.lib")

# Package: the zip mirrors the game folder, so Vortex (Stracker's Loader profile) or a manual extract just works.
$stage = Join-Path $out 'package'
Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue
$plugins = Join-Path $stage 'nativePC\plugins'
New-Item -ItemType Directory -Force $plugins | Out-Null
Copy-Item (Join-Path $out 'AutoLoadoutMHWorld.dll') $plugins
$notices = Join-Path $plugins 'AutoLoadoutMHWorld'
New-Item -ItemType Directory -Force $notices | Out-Null
# MinHook (BSD-2-Clause) requires its notice to ship with binaries.
$text = "AutoLoadoutMHWorld is MIT licensed (see the LICENSE in its repository).`r`n" +
    "It contains MinHook and the Hacker Disassembler Engine, used under these terms:`r`n`r`n" +
    (Get-Content (Join-Path $root 'third_party\minhook\LICENSE.txt') -Raw)
Set-Content (Join-Path $notices 'THIRD-PARTY-NOTICES.txt') $text -Encoding utf8
$zip = Join-Path $out "AutoLoadoutMHWorld-$Version.zip"
Remove-Item $zip -Force -ErrorAction SilentlyContinue
Compress-Archive -Path (Join-Path $stage 'nativePC') -DestinationPath $zip
Write-Host "built $zip"
