# Builds the sound processing for the PC and compares it with NumPy and SciPy.
$ErrorActionPreference = 'Stop'
$out = Join-Path $PSScriptRoot '..\build\host'
New-Item -ItemType Directory -Force $out | Out-Null
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -property installationPath
if (-not $vs) { throw 'Visual Studio with C++ not found' }
$dsp = "$env:USERPROFILE\STM32Cube\Repository\STM32Cube_FW_F4_V1.28.3\Drivers\CMSIS\DSP"
$fft = 'TransformFunctions\arm_rfft_fast_f32.c', 'TransformFunctions\arm_rfft_fast_init_f32.c', 'TransformFunctions\arm_cfft_f32.c',
  'TransformFunctions\arm_cfft_init_f32.c', 'TransformFunctions\arm_cfft_radix8_f32.c', 'TransformFunctions\arm_bitreversal2.c',
  'CommonTables\arm_common_tables.c', 'CommonTables\arm_const_structs.c' | ForEach-Object { "`"$dsp\Source\$_`"" }
Push-Location $out
try {
    cmd /c "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul 2>nul && cl /nologo /O2 /W3 /MP4 /LD /I`"$dsp\Include`" /I`"$dsp\PrivateInclude`" `"$PSScriptRoot\dsp_host.c`" `"$PSScriptRoot\..\src\noise_reduction.c`" `"$PSScriptRoot\..\src\voice_fx.c`" `"$PSScriptRoot\..\src\equaliser.c`" `"$PSScriptRoot\..\src\soundboard.c`" `"$PSScriptRoot\..\src\sounds.c`" $fft /Fe:dsp_host.dll"
    if ($LASTEXITCODE) { throw 'Compiling failed' }
} finally { Pop-Location }
# Test sentences, spoken by Windows
$speech = "$out\speech.wav"
if (-not (Test-Path $speech)) {
  Add-Type -AssemblyName System.Speech
  $voice = New-Object System.Speech.Synthesis.SpeechSynthesizer
  $voice.SetOutputToWaveFile($speech)
  $voice.Speak('The birch canoe slid on the smooth planks. Glue the sheet to the dark blue background. It is easy to tell the depth of a well. Rice is often served in round bowls.')
  $voice.Dispose()
}
$failed = 0
foreach ($test in 'test_dsp.py', 'test_noise.py', 'test_voice.py', 'test_soundboard.py', 'test_equaliser.py') {
  python "$PSScriptRoot\$test" (Resolve-Path "$out\dsp_host.dll")
  $failed += $LASTEXITCODE
}
exit $failed
