# Builds the firmware with the tools inside STM32CubeIDE.
#   .\build.ps1          build only
#   .\build.ps1 -Flash   build, then flash through the ST-Link
param([switch]$Flash)
$ErrorActionPreference = 'Stop'

$plugins = 'C:\ST\STM32CubeIDE\STM32CubeIDE\plugins'
function Find-Tool($plugin, $exe) {
    $t = Get-ChildItem "$plugins\*externaltools.$plugin*\tools\bin\$exe" | Sort-Object FullName | Select-Object -Last 1
    if (-not $t) { throw "$exe not found in $plugins" }
    $t.FullName
}
$cmake = Find-Tool 'cmake' 'cmake.exe'
$ninja = Find-Tool 'ninja' 'ninja.exe'
$gcc = Find-Tool 'gnu-tools-for-stm32' 'arm-none-eabi-gcc.exe'
$env:PATH = "$(Split-Path $gcc);$env:PATH"

& $cmake -S $PSScriptRoot -B "$PSScriptRoot\build" -G Ninja "-DCMAKE_MAKE_PROGRAM=$ninja" "-DCMAKE_TOOLCHAIN_FILE=$PSScriptRoot\toolchain.cmake"
if ($LASTEXITCODE) { throw 'CMake failed' }
& $cmake --build "$PSScriptRoot\build"
if ($LASTEXITCODE) { throw 'Build failed' }

if ($Flash) {
    $prog = Find-Tool 'cubeprogrammer' 'STM32_Programmer_CLI.exe'
    & $prog -q -c port=SWD mode=UR -w "$PSScriptRoot\build\audio_streamer.elf" -v -rst
    if ($LASTEXITCODE) { throw 'Flashing failed' }
}
