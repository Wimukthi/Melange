# The whole check quickly: lint, one build of everything, then all test programs and the pictures at the same time.
# powershell -NoProfile -ExecutionPolicy Bypass -File tools\check_fast.ps1      Read-only, as check.cmd all.
$root = Split-Path $PSScriptRoot -Parent
Set-Location $root
if (-not $env:MELANGE_BUILD) { $env:MELANGE_BUILD = 'C:\QwenProjects\Melange-build' }
$b = $env:MELANGE_BUILD
py -3 -I tools\lint.py
if ($LASTEXITCODE -ne 0) { exit 1 }
$vars = 'C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat'
cmd /c "call `"$vars`" >nul 2>&1 & cmake -S . -B `"$b`" -G Ninja -DCMAKE_BUILD_TYPE=Release >`"$b\configure.log`" 2>&1 & cmake --build `"$b`" -- -k 3 --quiet"
if ($LASTEXITCODE -ne 0) { exit 1 }
$jobs = foreach ($t in 'sparse', 'sim', 'analysis', 'sch', 'ui') {
    $p = Start-Process -FilePath "$b\${t}_tests.exe" -WorkingDirectory $root -PassThru -NoNewWindow -RedirectStandardOutput "$b\$t.out" -RedirectStandardError "$b\$t.err"
    [pscustomobject]@{ Name = $t; P = $p; H = $p.Handle }
}
$s = Start-Process -FilePath 'py' -ArgumentList '-3', '-I', 'tools\shots.py' -WorkingDirectory $root -PassThru -NoNewWindow -RedirectStandardOutput "$b\shots.out" -RedirectStandardError "$b\shots.err"
$jobs = @($jobs) + [pscustomobject]@{ Name = 'shots'; P = $s; H = $s.Handle }
$k = Start-Process -FilePath 'py' -ArgumentList '-3', '-I', 'tools\ask_check.py', "$b\Melange.exe", "$b\ask" -WorkingDirectory $root -PassThru -NoNewWindow -RedirectStandardOutput "$b\ask.out" -RedirectStandardError "$b\ask.err"
$jobs = @($jobs) + [pscustomobject]@{ Name = 'ask'; P = $k; H = $k.Handle }
$bad = 0
foreach ($j in $jobs) {
    $j.P.WaitForExit()
    if ($j.P.ExitCode -ne 0) { $bad++; Get-Content "$b\$($j.Name).out", "$b\$($j.Name).err" | Select-String 'FAIL|fail|error|exception' | Select-Object -First 30 }
    "{0}: exit {1}  {2}" -f $j.Name, $j.P.ExitCode, (Get-Content "$b\$($j.Name).out" -Tail 1)
}
# This one measures how long a frame takes, so nothing else may run beside it.
$p = Start-Process -FilePath "$b\app_tests.exe" -WorkingDirectory $root -PassThru -NoNewWindow -RedirectStandardOutput "$b\app.out" -RedirectStandardError "$b\app.err"
$h = $p.Handle
$p.WaitForExit()
if ($p.ExitCode -ne 0) { $bad++; Get-Content "$b\app.out", "$b\app.err" | Select-String 'FAIL|fail|error|exception' | Select-Object -First 30 }
"app: exit {0}  {1}" -f $p.ExitCode, (Get-Content "$b\app.out" -Tail 1)
exit $bad
