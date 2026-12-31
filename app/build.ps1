# Builds the app. With -Package: also makes the folder dist\AudioStreamer, which runs on
# other PCs without installation.
param([switch]$Package)
$ErrorActionPreference = 'Stop'
$qt = 'C:\Qt\6.12.1\msvc2022_64'
$env:PATH = "C:\Qt\Tools\CMake_64\bin;C:\Qt\Tools\Ninja;$env:SystemRoot\System32;$env:PATH"
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -property installationPath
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
