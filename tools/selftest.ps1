# Starts Skyrim through SKSE with the mod's own test switched on, waits for it to finish, and prints the results.
# The test starts a new game in a test room, saves once as "PathOfTamrielSelfTest", and closes the game at the end.
#   powershell -ExecutionPolicy Bypass -File tools\selftest.ps1 -Game "D:\SteamLibrary\steamapps\common\Skyrim Special Edition"
param([Parameter(Mandatory)][string]$Game, [int]$Minutes = 6)
$log = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'My Games\Skyrim Special Edition\SKSE\PathOfTamriel.log'
if (Get-Process SkyrimSE -ErrorAction SilentlyContinue) { 'Skyrim is already running. Close it first.'; exit 1 }
$start = Get-Date
$env:POT_SELFTEST = '1'
Start-Process -FilePath (Join-Path $Game 'skse64_loader.exe') -WorkingDirectory $Game
$env:POT_SELFTEST = $null
Start-Sleep -Seconds 15
$process = Get-Process SkyrimSE -ErrorAction SilentlyContinue | Where-Object { $_.StartTime -gt $start }
while ($process -and -not $process.HasExited -and (Get-Date) -lt $start.AddMinutes($Minutes)) { Start-Sleep -Seconds 2 }
if ($process -and -not $process.HasExited) { 'It took too long, so the game is closed.'; Stop-Process -Id $process.Id -Force }
if ((Get-Item $log).LastWriteTime -gt $start) { Get-Content $log } else { 'The mod wrote no log.' }
"Took $([int]((Get-Date) - $start).TotalSeconds) seconds."
