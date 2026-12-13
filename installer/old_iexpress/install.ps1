# M-Track3r installer payload: per-user install (no admin needed), with a choosable install folder.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
[System.Windows.Forms.Application]::EnableVisualStyles()
$name   = 'M-Track3r'
$old    = 'Madtrack3r'   # the earlier name of this program: an existing install of it is replaced
$ver    = '0.1.0 beta 1'
$key    = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\$name"

# default folder: where it was installed before (an update stays where it is), else %LOCALAPPDATA%\Programs\Madtrack3r
$default = Join-Path $env:LOCALAPPDATA "Programs\$name"
$oldKey = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\$old"
try { $prev = (Get-ItemProperty $oldKey -ErrorAction Stop).InstallLocation; if ($prev) { $default = $prev } } catch {}
try { $prev = (Get-ItemProperty $key -ErrorAction Stop).InstallLocation; if ($prev) { $default = $prev } } catch {}

# folder chooser
$form = New-Object System.Windows.Forms.Form
$form.Text = "$name setup"; $form.StartPosition = 'CenterScreen'; $form.FormBorderStyle = 'FixedDialog'
$form.MaximizeBox = $false; $form.MinimizeBox = $false; $form.ClientSize = New-Object System.Drawing.Size(520, 150)
$form.Font = New-Object System.Drawing.Font('Segoe UI', 9)
$lbl = New-Object System.Windows.Forms.Label
$lbl.Text = "Install $name $ver to this folder:"; $lbl.Location = '14,14'; $lbl.Size = '490,20'
$box = New-Object System.Windows.Forms.TextBox
$box.Text = $default; $box.Location = '14,40'; $box.Size = '400,24'
$browse = New-Object System.Windows.Forms.Button
$browse.Text = 'Browse...'; $browse.Location = '422,38'; $browse.Size = '84,27'
$browse.Add_Click({
    $d = New-Object System.Windows.Forms.FolderBrowserDialog
    $d.Description = 'Choose the install folder'; $d.ShowNewFolderButton = $true
    if ($box.Text -and (Test-Path (Split-Path $box.Text -Parent) -ErrorAction SilentlyContinue)) { $d.SelectedPath = Split-Path $box.Text -Parent }
    if ($d.ShowDialog() -eq 'OK') {
        $p = $d.SelectedPath
        if ((Split-Path $p -Leaf) -ne $name -and -not (Test-Path (Join-Path $p "$name.exe"))) { $p = Join-Path $p $name }
        $box.Text = $p
    }
})
$note = New-Object System.Windows.Forms.Label
$note.Text = "Songs and settings are kept in your user profile, whatever folder you pick."; $note.Location = '14,76'; $note.Size = '490,20'
$ok = New-Object System.Windows.Forms.Button
$ok.Text = 'Install'; $ok.Location = '336,108'; $ok.Size = '84,28'; $ok.DialogResult = 'OK'
$cancel = New-Object System.Windows.Forms.Button
$cancel.Text = 'Cancel'; $cancel.Location = '428,108'; $cancel.Size = '78,28'; $cancel.DialogResult = 'Cancel'
$form.AcceptButton = $ok; $form.CancelButton = $cancel
$form.Controls.AddRange(@($lbl, $box, $browse, $note, $ok, $cancel))
if ($form.ShowDialog() -ne 'OK') { exit 0 }
$target = $box.Text.Trim().TrimEnd('\')
if (-not $target) { exit 0 }

try {
    Get-Process -Name $name, $old -ErrorAction SilentlyContinue | Stop-Process -Force
    Start-Sleep -Milliseconds 400
    New-Item -ItemType Directory -Force -Path $target | Out-Null
    $src = $PSScriptRoot
    Copy-Item "$src\$name.exe", "$src\uninstall.ps1" -Destination $target -Force
    if (Test-Path "$src\steam_api64.dll") { Copy-Item "$src\steam_api64.dll" $target -Force }
    if (Test-Path "$src\M-Track3r-Bridge32.exe") { Copy-Item "$src\M-Track3r-Bridge32.exe" $target -Force }   # hosts 32-bit VST2 plug-ins
    if (Test-Path "$src\README.txt") { Copy-Item "$src\README.txt" $target -Force }
    if (Test-Path "$src\manual.html") { Copy-Item "$src\manual.html" $target -Force }   # Help > Instruction manual

    # remove what the old name left behind: its program file, shortcuts and uninstall entry (songs and settings are not touched)
    Remove-Item (Join-Path $target "$old.exe") -Force -ErrorAction SilentlyContinue
    foreach ($dir in @([Environment]::GetFolderPath('Programs'), [Environment]::GetFolderPath('Desktop'))) { Remove-Item (Join-Path $dir "$old.lnk") -Force -ErrorAction SilentlyContinue }
    Remove-Item $oldKey -Recurse -Force -ErrorAction SilentlyContinue

    $sh = New-Object -ComObject WScript.Shell
    $exe = Join-Path $target "$name.exe"
    foreach ($dir in @([Environment]::GetFolderPath('Programs'), [Environment]::GetFolderPath('Desktop'))) {
        $lnk = $sh.CreateShortcut((Join-Path $dir "$name.lnk"))
        $lnk.TargetPath = $exe; $lnk.WorkingDirectory = $target; $lnk.IconLocation = "$exe,0"; $lnk.Save()
    }

    # double-click on a .tkr song opens it in M-Track3r (per-user association, no admin needed)
    $cls = 'HKCU:\Software\Classes'
    New-Item -Path "$cls\.tkr" -Force | Out-Null
    Set-ItemProperty "$cls\.tkr" '(default)' 'MTrack3r.Song'
    New-Item -Path "$cls\MTrack3r.Song" -Force | Out-Null
    Set-ItemProperty "$cls\MTrack3r.Song" '(default)' 'M-Track3r song'
    New-Item -Path "$cls\MTrack3r.Song\DefaultIcon" -Force | Out-Null
    Set-ItemProperty "$cls\MTrack3r.Song\DefaultIcon" '(default)' "`"$exe`",0"
    New-Item -Path "$cls\MTrack3r.Song\shell\open\command" -Force | Out-Null
    Set-ItemProperty "$cls\MTrack3r.Song\shell\open\command" '(default)' "`"$exe`" `"%1`""
    Add-Type -Namespace Win32 -Name Shell -MemberDefinition '[System.Runtime.InteropServices.DllImport("shell32.dll")] public static extern void SHChangeNotify(int e, uint f, IntPtr a, IntPtr b);'
    [Win32.Shell]::SHChangeNotify(0x08000000, 0, [IntPtr]::Zero, [IntPtr]::Zero)

    New-Item -Path $key -Force | Out-Null
    Set-ItemProperty $key DisplayName "$name $ver"
    Set-ItemProperty $key DisplayVersion '0.1.0'
    Set-ItemProperty $key Publisher $name
    Set-ItemProperty $key InstallLocation $target
    Set-ItemProperty $key DisplayIcon $exe
    Set-ItemProperty $key NoModify 1
    Set-ItemProperty $key NoRepair 1
    Set-ItemProperty $key UninstallString "powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File `"$target\uninstall.ps1`""

    $r = [System.Windows.Forms.MessageBox]::Show("$name $ver was installed to:`n$target`n`nStart it now?", "$name setup", 'YesNo', 'Information')
    if ($r -eq 'Yes') { Start-Process $exe -WorkingDirectory $target }
} catch {
    [System.Windows.Forms.MessageBox]::Show("Installation failed:`n$($_.Exception.Message)", "$name setup", 'OK', 'Error') | Out-Null
    exit 1
}
