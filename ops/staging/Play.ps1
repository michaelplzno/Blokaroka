# Start a single playtest with a staging feed. No saved settings change.
param([switch]$Operator)
$exe = Join-Path $PSScriptRoot '../../build/staging/windows/Release/Blokaroka.exe'
if (!(Test-Path -LiteralPath $exe)) { throw 'Build the staging Windows client first.' }
if (Get-Process -Name Blokaroka -ErrorAction SilentlyContinue) {
    throw 'Close the running game so its save is complete before the playtest.'
}
$mode = if ($Operator) { 'staging-operator' } else { 'staging' }
$start = [System.Diagnostics.ProcessStartInfo]::new()
$start.FileName = (Resolve-Path -LiteralPath $exe).Path
$start.WorkingDirectory = Split-Path -Parent $start.FileName
$start.UseShellExecute = $false
$start.EnvironmentVariables['BLOKAROKA_TRAIN'] = $mode
[System.Diagnostics.Process]::Start($start) | Out-Null
