# Installs the game, lets it update itself from a pretended release, and removes it. Run from the project folder.
$ErrorActionPreference = 'Stop'
$d = "$env:LOCALAPPDATA\Programs\ARKIZA Flight Sim"; $exe = "$d\ARKIZA Flight Sim.exe"
$p = Start-Process dist/ARKIZA-Flight-Sim-Setup.exe -ArgumentList '/S' -Wait -PassThru
if ($p.ExitCode -ne 0) { throw "setup returned $($p.ExitCode)" }
foreach ($f in $exe, "$d\data\quads.json", "$([Environment]::GetFolderPath('Desktop'))\ARKIZA Flight Sim.lnk") {
  if (-not (Test-Path $f)) { throw "missing: $f" } }
$g = Start-Process $exe -ArgumentList '--help' -Wait -PassThru
if ($g.ExitCode -ne 0) { throw "game returned $($g.ExitCode)" }
'installed'
mkdir -Force r/latest/download, r/download/v99.0.0 | Out-Null
(Get-Content dist/update.json -Raw) -replace '"version": "[0-9.]+"', '"version": "99.0.0"' | Set-Content r/latest/download/update.json
Copy-Item dist/ARKIZA-Flight-Sim-Setup.exe r/download/v99.0.0/
$web = Start-Process python -ArgumentList '-m http.server 8123 --bind 127.0.0.1 --directory r' -PassThru
for ($i = 0; ; $i++) { # it can take a while to start
  try { Invoke-WebRequest http://127.0.0.1:8123/latest/download/update.json -TimeoutSec 2 | Out-Null; break }
  catch { if ($i -ge 40) { throw 'the test server did not start' }; Start-Sleep 1 } }
$env:FPVSIM_RELEASES = 'http://127.0.0.1:8123'
Remove-Item "$d\README.txt" # comes back only if the update really installs
$g = Start-Process $exe -ArgumentList '--update' -Wait -PassThru
if ($g.ExitCode -ne 0) { throw "update returned $($g.ExitCode)" }
for ($i = 0; $i -lt 40 -and -not (Test-Path "$d\README.txt"); $i++) { Start-Sleep 1 }
if (-not (Test-Path "$d\README.txt")) { throw 'the update did not install' }
'updated'
'x' | Add-Content r/download/v99.0.0/ARKIZA-Flight-Sim-Setup.exe # a damaged download must be refused
$g = Start-Process $exe -ArgumentList '--update' -Wait -PassThru
if ($g.ExitCode -ne 1) { throw "a damaged download returned $($g.ExitCode)" }
'damaged download refused'
Stop-Process $web; Start-Sleep 3; Get-Process 'ARKIZA Flight Sim' -ErrorAction SilentlyContinue | Stop-Process -Force; Start-Sleep 1
Start-Process "$d\uninstall.exe" -ArgumentList '/S' -Wait
for ($i = 0; $i -lt 20 -and (Test-Path $exe); $i++) { Start-Sleep 1 }
if (Test-Path $exe) { throw 'still installed' }
'removed'
