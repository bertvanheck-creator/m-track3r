Get-Process M-Track3r -ErrorAction SilentlyContinue | Stop-Process -Force
Set-Location C:\Users\bertv\Desktop\claude\tracker-daw
$cnt = [int]([regex]::Match((Get-Content Source\AnalogImportData.inc -Raw), 'kVaNumImported = (\d+)').Groups[1].Value)
$ph = (@('0.3') * $cnt) -join ', '
[System.IO.File]::WriteAllText("$PWD\Source\AnalogImportGains.inc", $ph + "`n")
cmd /c "$PWD\build.bat" *> build_log.txt
if (-not (Select-String -Path build_log.txt -Pattern 'Linking CXX executable|no work to do' -Quiet) -or (Select-String -Path build_log.txt -Pattern 'FAILED:' -Quiet)) { Get-Content build_log.txt | Select-String 'error' | Select-Object -First 10; throw 'BUILD FAILED' }
& .\build\TrackerDAW_artefacts\Release\M-Track3r.exe --va-gain-gen "$env:TEMP\import_gains.inc" --va-gain-gen-import | Out-Null
$t = Get-Content "$env:TEMP\import_gains.inc" -Raw
$n = ([regex]::Matches($t, 'needs gain')).Count
$all = [regex]::Matches(($t -split '//')[0], '[\d.]+') | ForEach-Object { [double]$_.Value }
"values: $($all.Count)  needing >1.5 or <0.02: $n ; at 1.5 cap: $(($all | Where-Object { $_ -ge 1.4999 }).Count) ; median: $(($all | Sort-Object)[[int]($all.Count/2)])"
