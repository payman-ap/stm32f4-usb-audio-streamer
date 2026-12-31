# Plays quiet test beeps on the sound output, through the ST-Link.
# Each 2-second round: one low beep on the left, then two high beeps on the right.
param([int]$Rounds = 10)
$ErrorActionPreference = 'Stop'

$plugins = 'C:\ST\STM32CubeIDE\STM32CubeIDE\plugins'
$nm = (Get-ChildItem "$plugins\*gnu-tools-for-stm32*\tools\bin\arm-none-eabi-nm.exe" | Select-Object -Last 1).FullName
$prog = (Get-ChildItem "$plugins\*externaltools.cubeprogrammer*\tools\bin\STM32_Programmer_CLI.exe" | Select-Object -Last 1).FullName
$line = & $nm "$PSScriptRoot\build\audio_streamer.elf" | Select-String ' audio_test_rounds$'
if (-not $line) { throw 'Build the firmware first: .\build.ps1 -Flash' }
$address = '0x' + $line.Line.Split(' ')[0]
& $prog -q -c port=SWD mode=HOTPLUG -w32 $address $Rounds | Out-Null
if ($LASTEXITCODE) { throw 'Could not reach the board through the ST-Link' }
"Playing $Rounds rounds ($($Rounds * 2) s)"
