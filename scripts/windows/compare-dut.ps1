#Requires -Version 5.1
<#
.SYNOPSIS
Compare DUT-off and DUT-on max holds through a running PeakEmi instance.
.EXAMPLE
.\compare-dut.ps1 -Sweeps 5 -StartMHz 30 -StopMHz 1000
#>
[CmdletBinding()]
param(
    [ValidateRange(1,10000)][int]$Sweeps = 5,
    [ValidateRange(0.000001,100000)][double]$StartMHz = 30,
    [ValidateRange(0.000001,100000)][double]$StopMHz = 1000,
    [ValidateRange(0,3600)][int]$SettleSeconds = 3,
    [ValidateRange(1,86400)][int]$TimeoutSeconds = 1800,
    [ValidateRange(0,100)][double]$ThresholdDb = 3,
    [ValidateRange(0,1000)][double]$PeakSeparationMHz = 0.1,
    [ValidateRange(1,65535)][int]$Port = 5026,
    [string]$OutputDirectory,
    [scriptblock]$SetDutOff,
    [scriptblock]$SetDutOn,
    [switch]$SkipPeakVerification
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if ($StopMHz -le $StartMHz) { throw 'StopMHz must exceed StartMHz.' }
if (-not $OutputDirectory) {
    $folder = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'PeakEmi comparisons'
    $OutputDirectory = Join-Path $folder ((Get-Date -Format 'yyyy-MM-dd_HHmmss') + '-' + [Guid]::NewGuid().ToString('N').Substring(0,6))
}
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
if (Test-Path -LiteralPath $OutputDirectory) {
    if (@(Get-ChildItem -LiteralPath $OutputDirectory -Force).Count) {
        throw 'Choose an empty output directory so existing measurements are preserved.'
    }
} else { $null = New-Item -ItemType Directory -Path $OutputDirectory }

$client = $null
$reader = $null
$writer = $null
$script:captureRunning = $false
function Ask-PeakEmi([string]$Command) {
    if ($Command.Contains("`n") -or $Command.Contains("`r")) { throw 'Commands must occupy one line.' }
    $writer.WriteLine($Command)
    $answer = $reader.ReadLine()
    if ($null -eq $answer) { throw 'PeakEmi disconnected.' }
    if ($answer.StartsWith('ERR')) { throw $answer }
    return $answer
}
function Set-DutState([string]$State, [scriptblock]$Action) {
    if ($Action) {
        Write-Host "Setting DUT $State..."
        $null = & $Action
    } else {
        $null = Read-Host "Turn the DUT $State; keep the cell and cables fixed. Press Enter when ready"
    }
    if ($SettleSeconds) { Start-Sleep -Seconds $SettleSeconds }
}
function Capture-MaxHold([string]$Name, [string]$FileStem) {
    $null = Ask-PeakEmi "CAPTURE $Sweeps"
    $script:captureRunning = $true
    $watch = [Diagnostics.Stopwatch]::StartNew()
    while ($true) {
        $json = Ask-PeakEmi 'CAPTURE?'
        $capture = $json | ConvertFrom-Json
        if ($capture.state -eq 'error') { throw "$Name failed: $($capture.error)" }
        if ($capture.state -eq 'complete') { break }
        if ($capture.state -ne 'capturing') { throw "$Name stopped unexpectedly ($($capture.state))." }
        if ($watch.Elapsed.TotalSeconds -ge $TimeoutSeconds) { throw "$Name timed out; partial data was not accepted." }
        Write-Progress -Activity $Name -Status "$($capture.completed_sweeps)/$Sweeps complete sweeps" -PercentComplete (100 * $capture.completed_sweeps / $Sweeps)
        Start-Sleep -Milliseconds 250
    }
    $script:captureRunning = $false
    Write-Progress -Activity $Name -Completed
    if ($capture.completed_sweeps -ne $Sweeps) { throw "$Name returned the wrong sweep count." }
    [IO.File]::WriteAllText((Join-Path $OutputDirectory "$FileStem.json"), $json, [Text.UTF8Encoding]::new($false))
    $null = Ask-PeakEmi ("CAPTURE CSV " + (Join-Path $OutputDirectory "$FileStem.csv"))
    $null = Ask-PeakEmi "CAPTURE KEEP $Name"
    Write-Host "$Name saved ($Sweeps sweeps)."
    return $capture
}

function Verify-ComparisonPeaks {
    $null = Ask-PeakEmi 'COMPARISON VERIFY'
    $script:captureRunning = $true
    $watch = [Diagnostics.Stopwatch]::StartNew()
    while ($true) {
        $json = Ask-PeakEmi 'COMPARISON VERIFY?'
        $verification = $json | ConvertFrom-Json
        if ($verification.state -eq 'error') { throw "Peak verification failed: $($verification.error)" }
        if ($verification.state -eq 'complete' -or $verification.state -eq 'skipped') { break }
        if ($verification.state -ne 'running') { throw "Peak verification stopped unexpectedly ($($verification.state))." }
        if ($watch.Elapsed.TotalSeconds -ge $TimeoutSeconds) { throw 'Peak verification timed out.' }
        $percent = if ($verification.target_points -gt 0) { 100 * $verification.completed_points / $verification.target_points } else { 0 }
        Write-Progress -Activity 'Verifying peaks' -Status "$($verification.completed_points)/$($verification.target_points) detector readings" -PercentComplete $percent
        Start-Sleep -Milliseconds 250
    }
    $script:captureRunning = $false
    Write-Progress -Activity 'Verifying peaks' -Completed
    [IO.File]::WriteAllText((Join-Path $OutputDirectory 'verification-status.json'), $json, [Text.UTF8Encoding]::new($false))
    $readings = Ask-PeakEmi 'RESULTS?'
    [IO.File]::WriteAllText((Join-Path $OutputDirectory 'verified-peaks.json'), $readings, [Text.UTF8Encoding]::new($false))
    return $verification
}

try {
    $client = [Net.Sockets.TcpClient]::new()
    $connection = $client.ConnectAsync('127.0.0.1', $Port)
    try {
        if (-not $connection.Wait(5000)) { throw 'Connection timed out.' }
    } catch {
        throw "Cannot connect to PeakEmi on 127.0.0.1:$Port. Open PeakEmi and enable Tools > Scripting interface. $($_.Exception.GetBaseException().Message)"
    }
    $stream = $client.GetStream()
    $stream.ReadTimeout = 10000
    $stream.WriteTimeout = 10000
    $encoding = [Text.UTF8Encoding]::new($false)
    $reader = [IO.StreamReader]::new($stream, $encoding)
    $writer = [IO.StreamWriter]::new($stream, $encoding)
    $writer.NewLine = "`n"
    $writer.AutoFlush = $true
    if ((Ask-PeakEmi 'CONNECTED?') -ne '1') { throw 'Connect the analyzer in PeakEmi first.' }
    if ((Ask-PeakEmi 'STATE?') -ne 'IDLE') { throw 'Stop the current run before starting this comparison.' }
    $startHz = [long][Math]::Round($StartMHz * 1000000)
    $stopHz = [long][Math]::Round($StopMHz * 1000000)
    $null = Ask-PeakEmi "SPAN $startHz,$stopHz"
    if (-not $SkipPeakVerification) { $null = Ask-PeakEmi 'COMPARISON CHECK' }
    Write-Host "Comparing $StartMHz-$StopMHz MHz; $Sweeps complete sweeps per state."
    Write-Host "Results: $OutputDirectory"
    Set-DutState 'OFF' $SetDutOff
    $off = Capture-MaxHold 'DUT off max hold' 'dut-off'
    Set-DutState 'ON and in its normal operating mode' $SetDutOn
    $on = Capture-MaxHold 'DUT on max hold' 'dut-on'

    if ($off.unit -ne $on.unit -or $off.instrument -ne $on.instrument -or
        (ConvertTo-Json -InputObject $off.config -Depth 100 -Compress) -cne (ConvertTo-Json -InputObject $on.config -Depth 100 -Compress)) {
        throw 'Settings, units or instrument changed between captures. Raw files were saved; repeat the comparison.'
    }
    if ($off.levels.Count -ne $on.levels.Count -or $off.frequency_hz.Count -ne $off.levels.Count -or
        $on.frequency_hz.Count -ne $on.levels.Count -or $off.levels.Count -lt 2) { throw 'Capture lengths do not match.' }
    $rows = for ($index = 0; $index -lt $off.levels.Count; ++$index) {
        $frequency = [double]$off.frequency_hz[$index]
        $baseline = [double]$off.levels[$index]
        $level = [double]$on.levels[$index]
        if ($frequency -ne [double]$on.frequency_hz[$index] -or
            [double]::IsNaN($baseline) -or [double]::IsInfinity($baseline) -or
            [double]::IsNaN($level) -or [double]::IsInfinity($level)) { throw 'Frequency grid mismatch or non-finite data.' }
        [pscustomobject][ordered]@{
            frequency_hz = $frequency
            off_max_hold = $baseline
            on_max_hold = $level
            unit = $off.unit
            delta_db = $level - $baseline
        }
    }
    $rows | Export-Csv -LiteralPath (Join-Path $OutputDirectory 'difference.csv') -NoTypeInformation -Encoding UTF8
    $ranked = @($rows | Where-Object { $_.delta_db -gt 0 } | Sort-Object delta_db -Descending)
    $peaks = [Collections.Generic.List[object]]::new()
    foreach ($row in $ranked) {
        $near = @($peaks | Where-Object { [Math]::Abs($_.frequency_hz - $row.frequency_hz) -lt $PeakSeparationMHz * 1000000 })
        if (-not $near.Count) { $peaks.Add($row) }
        if ($peaks.Count -ge 10) { break }
    }
    $above = @($rows | Where-Object { $_.delta_db -ge $ThresholdDb }).Count
    $summary = @(
        'PeakEmi DUT off/on debug comparison'
        "Range: $StartMHz-$StopMHz MHz"
        "Complete sweeps per state: $Sweeps; settling delay: $SettleSeconds s"
        "Levels: $($off.unit); differences: dB (DUT-on max hold minus DUT-off max hold)"
        "Bins at or above +$ThresholdDb dB: $above / $($rows.Count)"
        "Largest positive increases, separated by at least $PeakSeparationMHz MHz:"
    )
    if (-not $peaks.Count) { $summary += 'No positive increases in this capture.' }
    foreach ($peak in $peaks) {
        $summary += ('{0:F6} MHz: {1:+0.00;-0.00;0.00} dB (off {2:F2}, on {3:F2} {4})' -f ($peak.frequency_hz / 1000000), $peak.delta_db, $peak.off_max_hold, $peak.on_max_hold, $peak.unit)
    }
    $summary += 'Relative debugging result; noise and ambient signals can also change. No compliance verdict is implied.'
    $summary | Set-Content -LiteralPath (Join-Path $OutputDirectory 'summary.txt') -Encoding UTF8
    $null = Ask-PeakEmi ("COMPARISON LOAD " + $OutputDirectory)
    $null = Ask-PeakEmi ("SAVE " + (Join-Path $OutputDirectory 'comparison.session.json'))
    if (-not $SkipPeakVerification) {
        try {
            Write-Host 'DUT-on capture complete. Automatically measuring the comparison peaks...'
            $verification = Verify-ComparisonPeaks
            $summary += "Verification: $($verification.state); $($verification.completed_points)/$($verification.target_points) detector readings ($($verification.detectors -join ', '))."
        } catch {
            $failure = $_
            [IO.File]::WriteAllText((Join-Path $OutputDirectory 'verification-error.txt'), $failure.ToString(), [Text.UTF8Encoding]::new($false))
            try {
                if ($script:captureRunning) {
                    $null = Ask-PeakEmi 'ABORT'
                    $stopWatch = [Diagnostics.Stopwatch]::StartNew()
                    while ((Ask-PeakEmi 'STATE?') -ne 'IDLE' -and $stopWatch.Elapsed.TotalSeconds -lt 15) { Start-Sleep -Milliseconds 250 }
                }
                if ((Ask-PeakEmi 'STATE?') -eq 'IDLE') {
                    $script:captureRunning = $false
                    $null = Ask-PeakEmi ("SAVE " + (Join-Path $OutputDirectory 'comparison.session.json'))
                }
            } catch { Write-Warning 'The captured scans are saved; check PeakEmi before starting another run.' }
            throw $failure
        }
        $null = Ask-PeakEmi ("SAVE " + (Join-Path $OutputDirectory 'comparison.session.json'))
        $summary | Set-Content -LiteralPath (Join-Path $OutputDirectory 'summary.txt') -Encoding UTF8
    }
    $summary | ForEach-Object { Write-Host $_ }
    Write-Host 'Comparison workflow saved in comparison.session.json; verification outcome is recorded in summary.txt.'
    Write-Host "Saved comparison: $OutputDirectory"
} finally {
    if ($script:captureRunning -and $writer -and $reader) {
        try { $null = Ask-PeakEmi 'ABORT' } catch { Write-Warning 'Check PeakEmi and stop Live if it is still running.' }
    }
    if ($writer) { $writer.Dispose() }
    if ($reader) { $reader.Dispose() }
    if ($client) { $client.Dispose() }
}
