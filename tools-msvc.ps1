# Dot-source this to get Invoke-Msvc: runs a command line inside the Visual Studio x64 build environment.
function Find-Vcvars {
    $roots = @("$env:ProgramFiles\Microsoft Visual Studio", "${env:ProgramFiles(x86)}\Microsoft Visual Studio")
    foreach ($r in $roots) {
        $hit = Get-ChildItem -Path $r -Recurse -Filter vcvars64.bat -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($hit) { return $hit.FullName }
    }
    throw 'vcvars64.bat not found: install Visual Studio 2022 with the "Desktop development with C++" workload'
}
function Invoke-Msvc([string]$WorkDir, [string]$CommandLine) {
    $bat = Join-Path $env:TEMP 'autoloadout-msvc.bat'
    Set-Content $bat "@echo off`r`ncall `"$(Find-Vcvars)`" >nul`r`ncd /d `"$WorkDir`"`r`n$CommandLine`r`n"
    cmd /c $bat
    if ($LASTEXITCODE -ne 0) { throw "command failed ($LASTEXITCODE): $CommandLine" }
}
