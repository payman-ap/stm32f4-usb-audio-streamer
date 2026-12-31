# Sends random data to the board over USB and checks that the same data comes back.
param([int]$KB = 1024)
$ErrorActionPreference = 'Stop'

$dev = Get-PnpDevice -PresentOnly -Class Ports | Where-Object InstanceId -like 'USB\VID_0483&PID_5740*' | Select-Object -First 1
if (-not $dev) { throw 'Board not found as a USB serial port' }
if ($dev.FriendlyName -notmatch '\((COM\d+)\)') { throw "No COM port in '$($dev.FriendlyName)'" }
$name = $Matches[1]
"Found $($dev.FriendlyName), serial $($dev.InstanceId.Split('\')[-1])"

$port = New-Object System.IO.Ports.SerialPort $name, 115200
$port.ReadTimeout = 2000
$port.WriteTimeout = 2000
$port.ReadBufferSize = 65536
$port.Open()
try {
    $port.DiscardInBuffer()
    $rng = New-Object Random
    # Sizes around 64 bytes check the packet boundaries; then a bulk run.
    $sizes = @(1, 63, 64, 65, 127, 128, 129) + @(4096) * [math]::Ceiling($KB / 4)
    $total = 0
    $sw = [Diagnostics.Stopwatch]::StartNew()
    foreach ($n in $sizes) {
        $tx = New-Object byte[] $n
        $rx = New-Object byte[] $n
        $rng.NextBytes($tx)
        $port.Write($tx, 0, $n)
        $got = 0
        while ($got -lt $n) { $got += $port.Read($rx, $got, $n - $got) }
        if ([BitConverter]::ToString($tx) -ne [BitConverter]::ToString($rx)) { throw "Data mismatch after $total bytes" }
        $total += $n
    }
    $s = $sw.Elapsed.TotalSeconds
    if ($port.BytesToRead) { throw "$($port.BytesToRead) unexpected extra bytes" }
    'PASS: {0} bytes echoed without errors in {1:n1} s ({2:n0} KB/s each way)' -f $total, $s, ($total / 1024 / $s)
} finally { $port.Close() }
