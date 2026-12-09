param([string]$Task, [string]$Stage, [string]$Dir = (Split-Path $PSScriptRoot), [int]$Turns = 300, [string]$Wall = '60m')
Remove-Item Env:NoDefaultCurrentDirectoryInExePath -ErrorAction SilentlyContinue
Set-Location $Dir
$log = "C:\QwenProjects\qwencode-$Task.jsonl"
$p = "Do the task described in tasks/$Task.md, completely. The check command is exactly: cmd /c check.cmd $Stage  (add a test name to run only the tests whose name contains it). It is the only program you may run. " +
     "Read-only: tests, tools, tasks, SPEC.md, CMakeLists.txt, check.cmd, every header marked FIXED CONTRACT or FIXED DESIGN, and every other file the task calls read-only. Work only inside this folder. Add no experiment, backup or copied files, and leave no timing or debug output in the code: when you measure something, remove the measuring code before you finish. Keep going until the check passes; do not stop to ask questions."
$t = Get-Date
& C:\Users\filer\.local\bin\qwen.cmd $p --approval-mode auto-edit --allowed-tools "run_shell_command(cmd /c check.cmd)" --allowed-mcp-server-names none --max-session-turns $Turns --max-wall-time $Wall -o stream-json | Out-File -Encoding utf8 $log
"qwen exit $LASTEXITCODE after $([int]((Get-Date)-$t).TotalSeconds) s"
git status --short
& .\check.cmd $Stage | Select-Object -Last 25
"check exit $LASTEXITCODE"
