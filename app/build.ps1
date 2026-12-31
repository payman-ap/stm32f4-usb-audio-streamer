# Builds the app. With -Package: also makes the folder dist\AudioStreamer, which runs on
# other PCs without installation.
#   .\build.ps1 -Qt D:\Qt\6.8.3\msvc2022_64    uses this Qt; otherwise the newest one in C:\Qt
param([switch]$Package, [string]$Qt)
$ErrorActionPreference = 'Stop'
if (-not $Qt) {
  $Qt = Get-ChildItem 'C:\Qt\6.*\msvc*_64' -Directory -ErrorAction SilentlyContinue |
    Sort-Object { [version]$_.Parent.Name } | Select-Object -Last 1 -ExpandProperty FullName
}
if (-not $Qt -or -not (Test-Path "$Qt\bin\windeployqt.exe")) { throw 'Qt for MSVC not found. Give its folder: .\build.ps1 -Qt C:\Qt\6.8.3\msvc2022_64' }
$tools = Join-Path (Split-Path (Split-Path $Qt)) 'Tools' # CMake and Ninja can be installed with Qt
$env:PATH = "$tools\CMake_64\bin;$tools\Ninja;$env:SystemRoot\System32;$env:PATH"
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -property installationPath
if (-not $vs) { throw 'Visual Studio with "Desktop development with C++" not found' }
$vsCMake = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake" # or with Visual Studio
$env:PATH += ";$vsCMake\CMake\bin;$vsCMake\Ninja"
$build = "$PSScriptRoot\build\release"
cmd /c "call `"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul && cmake -S `"$PSScriptRoot`" -B `"$build`" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=$($qt -replace '\\','/') && cmake --build `"$build`""
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }

if ($Package) {
  $dist = "$PSScriptRoot\dist\AudioStreamer"
  New-Item -ItemType Directory -Force $dist | Out-Null
  Copy-Item "$build\AudioStreamer.exe" $dist
  & "$qt\bin\windeployqt.exe" --release --no-translations --no-compiler-runtime --qmldir "$PSScriptRoot\qml" "$dist\AudioStreamer.exe" | Out-Null
  if ($LASTEXITCODE -ne 0) { throw 'windeployqt failed' }
  # Microsoft's runtime next to the program, so that nothing must be installed
  $crt = Get-ChildItem "$vs\VC\Redist\MSVC\*\x64\Microsoft.VC*.CRT" -Directory | Sort-Object FullName | Select-Object -Last 1
  Copy-Item "$($crt.FullName)\*.dll" $dist
  Write-Host "Ready: $dist"
}
