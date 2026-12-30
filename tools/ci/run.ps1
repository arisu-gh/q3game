$ErrorActionPreference = "Continue"
$game = "$PWD\build\Release"
$cdb = "C:\Program Files (x86)\Windows Kits\10\Debuggers\x64\cdb.exe"
Write-Host "cdb present: $(Test-Path $cdb)"
Get-ChildItem -Recurse $game -Include *.exe,*.pk3,SDL2.dll,opengl32.dll | ForEach-Object { "{0} {1}" -f $_.Length, $_.Name }

function Run($name, $cfg, $seconds) {
  Write-Host "`n================ $name ================"
  $h = "$env:RUNNER_TEMP\$name"
  New-Item -ItemType Directory -Force "$h\hardline" | Out-Null
  Set-Content "$h\hardline\go.cfg" $cfg
  $a = "+set fs_homepath `"$h`" +set logfile 2 +exec go.cfg"
  $p = Start-Process $cdb -ArgumentList "-g -G -y `"$game`" -c `".echo CRASHED; .lastevent; .ecxr; kn 30; q`" `"$game\play-hardline.exe`" $a" -PassThru -RedirectStandardOutput "$h\cdb.txt" -WorkingDirectory $game
  if (-not $p.WaitForExit($seconds * 1000)) {
    Write-Host "STILL RUNNING after $seconds s"
    $g = Get-Process play-hardline -ErrorAction SilentlyContinue
    if ($g) {
      Write-Host "responding: $($g.Responding) cpu: $($g.CPU)"
      & $cdb -pv -p $g.Id -y $game -c "~*kn 20; qd" 2>&1 | Select-Object -Last 80
    }
    Stop-Process -Name play-hardline,cdb -Force -ErrorAction SilentlyContinue
  }
  Write-Host "---- debugger ----"
  Get-Content "$h\cdb.txt" | Where-Object { $_ -notmatch "^ModLoad" } | Select-Object -Last 60
  Write-Host "---- console log ----"
  Get-Content "$h\hardline\qconsole.log" -ErrorAction SilentlyContinue | Select-Object -Last 90
  foreach ($f in Get-ChildItem "$h\hardline\screenshots\*.jpg" -ErrorAction SilentlyContinue) {
    Add-Type -AssemblyName System.Drawing
    $img = [System.Drawing.Image]::FromFile($f.FullName)
    $small = New-Object System.Drawing.Bitmap $img, 320, 180
    $ms = New-Object System.IO.MemoryStream
    $small.Save($ms, [System.Drawing.Imaging.ImageFormat]::Jpeg)
    Write-Host "SHOT $($f.BaseName) $([Convert]::ToBase64String($ms.ToArray()))"
  }
}

Run "menu" "wait 60`nscreenshotJPEG menu`nwait 10`nquit" 120
Run "match" "devmap depot`nwait 100`nteam free`nwait 300`nscreenshotJPEG match`nwait 10`nquit" 240
Run "bots" "set hl_bots 6`nmap outpost`nwait 100`nteam free`nwait 600`nscreenshotJPEG bots`nwait 10`nquit" 300
