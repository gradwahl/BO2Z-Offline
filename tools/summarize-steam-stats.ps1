# Read-only summary of BO2 Zombies Steam stats log entries in a test window.
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][datetime]$Start,
    [datetime]$End = (Get-Date),
    [string]$LogPath = (Join-Path ([Environment]::GetEnvironmentVariable('ProgramFiles(x86)')) 'Steam\logs\stats_log.txt')
)
$ErrorActionPreference = 'Stop'
if ($End -lt $Start) { throw 'End must be after Start.' }
if (-not (Test-Path -LiteralPath $LogPath -PathType Leaf)) {
    throw 'Steam stats log not found; specify -LogPath.'
}
$Start = $Start.AddTicks(-($Start.Ticks % [TimeSpan]::TicksPerSecond))
$rules = [ordered]@{
    'Loaded schema from disk' = 'Schema loaded'
    'Loading stats from disk...success' = 'Local stats loaded'
    'no connection to Steam' = 'No Steam connection'
    'no upload needed' = 'No upload needed'
    'no stats data in server response, we must be up to date' = 'Server reports up to date'
}
$counts = [ordered]@{}
foreach ($label in $rules.Values) { $counts[$label] = 0 }
$counts['Other stats event'] = 0
$total = 0
Write-Output ('AppID 212910 | {0:yyyy-MM-dd HH:mm:ss} to {1:yyyy-MM-dd HH:mm:ss} (local time)' -f $Start,$End)
Get-Content -LiteralPath $LogPath | ForEach-Object {
    if ($_ -match '^\[(?<stamp>\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2})\]\s+\[AppID 212910\]\s+(?<message>.*)$') {
        $time = [datetime]::ParseExact($Matches.stamp,'yyyy-MM-dd HH:mm:ss',[Globalization.CultureInfo]::InvariantCulture)
        $message = $Matches.message
        if ($time -ge $Start -and $time -le $End) {
            $total++
            $label = 'Other stats event'
            foreach ($phrase in $rules.Keys) {
                if ($message.Contains($phrase)) { $label = $rules[$phrase]; break }
            }
            $counts[$label]++
            Write-Output ('{0:yyyy-MM-dd HH:mm:ss} | {1}' -f $time,$label)
        }
    }
}
Write-Output "Total matching records: $total"
foreach ($label in $counts.Keys) {
    Write-Output ('{0}: {1}' -f $label,$counts[$label])
}
Write-Output 'Only classified messages are printed; absence of records is not proof of absence of API calls.'
