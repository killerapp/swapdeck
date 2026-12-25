# Tries `swapdeck gpu` with real programs at once. It needs no graphics card and uses a folder of its own.
param([string]$Exe = '.\swapdeck.exe')
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$Exe = (Resolve-Path $Exe).Path
$env:SWAPDECK_GPU = Join-Path ([IO.Path]::GetTempPath()) "swapdeck-gpu-$PID"
function Gpu { & $Exe gpu @args }
$script:bad = 0
function Need($ok, $what) { if ($ok) { "ok: $what" } else { $script:bad++; "FAILED: $what"; Gpu status; Gpu events } }
function Start-Gpu([string]$line) { Start-Process $Exe "gpu $line" -PassThru -NoNewWindow }
$ping = 'ping -n'
try {
    Gpu init --memory 24564 | Out-Null
    $file = Join-Path $env:SWAPDECK_GPU 'rules.json'
    (Get-Content $file -Raw) -replace '"quiet": 60', '"quiet": 2' -replace '"grace": 60', '"grace": 2' | Set-Content $file

    Gpu run --project code '--' cmd /c 'if defined SWAPDECK_TURN (exit 7) else (exit 1)'
    Need ($LASTEXITCODE -eq 7) 'run hands on the exit code and the turn'

    # Two that fit together, and one that has to wait for both.
    $a = Start-Gpu "run --project a --memory 9.7G --load 40 -- $ping 5 127.0.0.1"
    $b = Start-Gpu "run --project b --memory 1600 --load 30 -- $ping 5 127.0.0.1"
    Start-Sleep 2
    $c = Start-Gpu 'run --project c --alone -- cmd /c exit 0'
    Start-Sleep 1
    $now = Gpu status --json | ConvertFrom-Json
    Need ($now.holding.Count -eq 2 -and $now.waiting.Count -eq 1) 'two share the card and the third waits'
    $a, $b, $c | ForEach-Object { $_.WaitForExit() }
    Need (((Gpu events --json --what granted,finished | ConvertFrom-Json).project -join ' ') -match 'c c$') 'the third ran last'

    # Many at once: each gets its turn and its own number.
    $all = 1..12 | ForEach-Object { Start-Gpu "run --project many --alone -- cmd /c exit 0" }
    $all | ForEach-Object { $_.WaitForExit() }
    $done = @(Gpu events --json --project many --what finished | ConvertFrom-Json)
    Need ($done.Count -eq 12 -and ($done.turn | Sort-Object -Unique).Count -eq 12) 'twelve programs at once each had a turn'

    # Killed: what it ran ends with it, and the card comes free after a warning.
    $dead = Start-Gpu "run --project dead --alone -- cmd /c start /b $ping 78 127.0.0.1 & $ping 77 127.0.0.1"
    Start-Sleep 2
    $dead.Kill(); $dead.WaitForExit(); Start-Sleep 1
    $left = @(Get-CimInstance Win32_Process -Filter "Name = 'PING.EXE'" | Where-Object CommandLine -Match '77|78')
    Need ($left.Count -eq 0) 'a killed run takes its program and what that started along'
    Gpu run --project after --alone '--' cmd /c exit 0
    Need ($LASTEXITCODE -eq 0) 'the card comes free after a crash'
    Need (((Gpu events --json --project dead | ConvertFrom-Json).what -join ' ') -eq 'asked granted quiet expired') 'a warning came first'

    # A pause: the first asks to go on later, and does.
    $shot = Join-Path $env:SWAPDECK_GPU 'shot.cmd'
    @('@echo off', 'if exist "%~dp0paused" exit /b 0', ':again', 'ping -n 2 127.0.0.1 >nul', "`"$Exe`" gpu beat %SWAPDECK_TURN% >nul",
        'if not errorlevel 10 goto again', 'echo x>"%~dp0paused"', 'exit /b 10') | Set-Content $shot
    $film = Start-Gpu "run --project film --alone --gives-way -- cmd /c `"$shot`""
    Start-Sleep 2
    Gpu run --project urgent --alone --priority 5 '--' cmd /c exit 0
    $film.WaitForExit()
    Need (((Gpu events --json --what granted,finished --project film | ConvertFrom-Json).what -join ' ') -eq 'granted finished granted finished') 'a paused job goes on afterwards'

    # A folder that others use for turns.
    $turn = Join-Path $env:SWAPDECK_GPU 'turn'
    $r = Get-Content $file -Raw | ConvertFrom-Json; $r.turn_folder = $turn; $r | ConvertTo-Json -Depth 9 | Set-Content $file
    New-Item -ItemType Directory $turn | Out-Null; 'someone' | Set-Content (Join-Path $turn 'who.txt')
    $wait = Start-Gpu "run --project polite --alone -- $ping 4 127.0.0.1"
    Start-Sleep 2
    Need (((Gpu status) -join ' ') -match 'someone.*Waiting') 'waits for the other programs'
    Remove-Item $turn -Recurse; Start-Sleep 2
    Need (Test-Path (Join-Path $turn 'swapdeck-gpu.txt')) 'then holds the folder itself'
    $wait.WaitForExit()
    Need (!(Test-Path $turn)) 'and removes it at the end'

    Gpu tell --what restart-planned --text 'in an hour'
    $first = @(Gpu events --json --reader me | ConvertFrom-Json)
    $again = @(Gpu events --json --reader me | ConvertFrom-Json)
    Need ($first[-1].what -eq 'restart-planned' -and $again.Count -eq 0) 'a reader gets each event once'
    if ($script:bad) { throw "$script:bad checks failed" }
} finally { Remove-Item $env:SWAPDECK_GPU -Recurse -Force -ErrorAction SilentlyContinue }
