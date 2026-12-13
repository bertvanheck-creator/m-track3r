Add-Type -AssemblyName System.Windows.Forms
$name = 'M-Track3r'
$target = $PSScriptRoot   # the uninstaller sits in the install folder, wherever the user chose it
if ([System.Windows.Forms.MessageBox]::Show("Remove $name from this computer?`n(Your songs and settings are kept.)", "$name uninstall", 'YesNo', 'Question') -ne 'Yes') { exit }
Get-Process -Name $name -ErrorAction SilentlyContinue | Stop-Process -Force
foreach ($dir in @([Environment]::GetFolderPath('Programs'), [Environment]::GetFolderPath('Desktop'))) { Remove-Item (Join-Path $dir "$name.lnk") -Force -ErrorAction SilentlyContinue }
Remove-Item "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\$name" -Recurse -Force -ErrorAction SilentlyContinue
Remove-Item 'HKCU:\Software\Classes\MTrack3r.Song' -Recurse -Force -ErrorAction SilentlyContinue
if ((Get-ItemProperty 'HKCU:\Software\Classes\.tkr' -ErrorAction SilentlyContinue).'(default)' -eq 'MTrack3r.Song') { Remove-Item 'HKCU:\Software\Classes\.tkr' -Recurse -Force -ErrorAction SilentlyContinue }
# remove only the files the installer put there (the folder may be one the user picked and shares), then the folder if it is empty
$files = @("$name.exe", 'steam_api64.dll', 'M-Track3r-Bridge32.exe', 'README.txt', 'manual.html', 'uninstall.ps1') | ForEach-Object { "`"$target\$_`"" }
Start-Process cmd.exe -ArgumentList ("/c timeout /t 2 /nobreak >nul & del /f /q " + ($files -join ' ') + " & rmdir `"$target`"") -WindowStyle Hidden
[System.Windows.Forms.MessageBox]::Show("$name was removed.", "$name uninstall", 'OK', 'Information') | Out-Null
