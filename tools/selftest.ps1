# Starts Skyrim through SKSE with the mod's own test switched on, waits for it to finish, and prints the results.
# The test starts a new game in a test room, saves once as "PathOfTamrielSelfTest", and closes the game at the end.
# With -Pictures it also saves pictures of the game's window in that folder, but only while the game is in front.
# -Part '2/4' tests the second quarter of all skills and supports instead of everything else, and
# -Part 'only:pincushion,winch' just these.
#   powershell -ExecutionPolicy Bypass -File tools\selftest.ps1 -Game "D:\SteamLibrary\steamapps\common\Skyrim Special Edition"
param([Parameter(Mandatory)][string]$Game, [string]$Pictures, [int]$Minutes = 6, [string]$Part = '1')
$log = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'My Games\Skyrim Special Edition\SKSE\PathOfTamriel.log'
if (Get-Process SkyrimSE -ErrorAction SilentlyContinue) { 'Skyrim is already running. Close it first.'; exit 1 }
Add-Type -AssemblyName System.Drawing
Add-Type -Namespace Pot -Name Window -MemberDefinition '
	[DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
	[DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
	[DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr window, int[] sides);'
[void][Pot.Window]::SetProcessDPIAware()

function Save-Picture($process, $name) {
	$process.Refresh()
	$window = $process.MainWindowHandle
	if ($window -eq [IntPtr]::Zero -or [Pot.Window]::GetForegroundWindow() -ne $window) { "No picture of ${name}: the game is not in front."; return }
	$sides = New-Object int[] 4
	[void][Pot.Window]::GetWindowRect($window, $sides)
	$picture = New-Object Drawing.Bitmap ($sides[2] - $sides[0]), ($sides[3] - $sides[1])
	$canvas = [Drawing.Graphics]::FromImage($picture)
	$canvas.CopyFromScreen($sides[0], $sides[1], 0, 0, $picture.Size)
	$picture.Save((Join-Path $Pictures "$name.png"))
	$canvas.Dispose()
	$picture.Dispose()
}

if ($Pictures) { New-Item -ItemType Directory -Force $Pictures | Out-Null }
$start = Get-Date
$env:POT_SELFTEST = $Part
Start-Process -FilePath (Join-Path $Game 'skse64_loader.exe') -WorkingDirectory $Game
$env:POT_SELFTEST = $null
Start-Sleep -Seconds 12
$process = Get-Process SkyrimSE -ErrorAction SilentlyContinue | Where-Object { $_.StartTime -gt $start }
$taken = 0
while ($process -and -not $process.HasExited -and (Get-Date) -lt $start.AddMinutes($Minutes)) {
	Start-Sleep -Milliseconds 300
	if ($Pictures -and (Get-Item $log).LastWriteTime -gt $start) {
		$asked = @(Select-String -LiteralPath $log -Pattern 'SELFTEST shot (\S+)')
		for (; $taken -lt $asked.Count; ++$taken) { Save-Picture $process $asked[$taken].Matches[0].Groups[1].Value }
	}
}
if ($process -and -not $process.HasExited) { 'It took too long, so the game is closed.'; Stop-Process -Id $process.Id -Force }
if ((Get-Item $log).LastWriteTime -gt $start) { Get-Content $log } else { 'The mod wrote no log.' }
"Took $([int]((Get-Date) - $start).TotalSeconds) seconds."
