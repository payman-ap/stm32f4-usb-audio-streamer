# Builds the sound processing for the PC and compares it with NumPy and SciPy.
$ErrorActionPreference = 'Stop'
$out = Join-Path $PSScriptRoot '..\build\host'
New-Item -ItemType Directory -Force $out | Out-Null
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -property installationPath
if (-not $vs) { throw 'Visual Studio with C++ not found' }
Push-Location $out
try {
    cmd /c "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul 2>nul && cl /nologo /O2 /W3 /LD `"$PSScriptRoot\dsp_host.c`" /Fe:dsp_host.dll"
    if ($LASTEXITCODE) { throw 'Compiling failed' }
} finally { Pop-Location }
python "$PSScriptRoot\test_dsp.py" (Resolve-Path "$out\dsp_host.dll")
exit $LASTEXITCODE
