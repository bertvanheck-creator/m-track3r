# Builds M-Track3r-<version>-Setup.exe with Windows' built-in IExpress (no extra tools needed). The version comes from ..\version.txt.
$root = Split-Path $PSScriptRoot -Parent
$version = (Get-Content (Join-Path $root 'version.txt') -Raw).Trim()          # e.g. 0.1.0-beta2
$pretty  = $version -replace '-beta(\d+)', ' beta $1'                         # e.g. 0.1.0 beta 2
$numeric = $version -replace '-.*', ''                                        # e.g. 0.1.0
$exe  = Join-Path $root 'build\TrackerDAW_artefacts\Release\M-Track3r.exe'
if (-not (Test-Path $exe)) { throw "Build the app first: $exe not found" }
$stage = Join-Path $PSScriptRoot 'stage'
Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory $stage | Out-Null
Copy-Item (Join-Path $root 'third_party\steam\steam_api64.dll') $stage -ErrorAction Stop
Copy-Item (Join-Path $root 'build\TrackerDAW_artefacts\Release\M-Track3r-Bridge32.exe') $stage -ErrorAction Stop
Copy-Item $exe, "$PSScriptRoot\install.ps1", "$PSScriptRoot\uninstall.ps1", "$PSScriptRoot\README.txt" $stage
# the instruction manual (Help > Instruction manual): one self-contained HTML file, rebuilt here so its version number is right
& (Join-Path $root 'manual\build_manual.ps1') | Out-Null
Copy-Item (Join-Path $root 'manual\manual.html') $stage -ErrorAction Stop
# stamp the version into the packaged copies
(Get-Content "$stage\install.ps1" -Raw) -replace "\$ver\s*=\s*'[^']*'", "`$ver    = '$pretty'" -replace "DisplayVersion '[^']*'", "DisplayVersion '$numeric'" | Set-Content "$stage\install.ps1" -Encoding UTF8
(Get-Content "$stage\README.txt" -Raw) -replace '^M-Track3r - .*', "M-Track3r - $pretty" | Set-Content "$stage\README.txt" -Encoding UTF8
$out = Join-Path $root "M-Track3r-$version-Setup.exe"
Remove-Item $out -Force -ErrorAction SilentlyContinue
$sed = @"
[Version]
Class=IEXPRESS
SEDVersion=3
[Options]
PackagePurpose=InstallApp
ShowInstallProgramWindow=0
HideExtractAnimation=1
UseLongFileName=1
InsideCompressed=0
CAB_FixedSize=0
CAB_ResvCodeSigning=0
RebootMode=N
InstallPrompt=%InstallPrompt%
DisplayLicense=
FinishMessage=
TargetName=$out
FriendlyName=M-Track3r setup
AppLaunched=%AppLaunched%
PostInstallCmd=<None>
AdminQuietInstCmd=
UserQuietInstCmd=
SourceFiles=SourceFiles
[Strings]
InstallPrompt=Install M-Track3r $pretty for the current user?
AppLaunched=powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File install.ps1
FILE0="M-Track3r.exe"
FILE1="install.ps1"
FILE2="uninstall.ps1"
FILE3="README.txt"
FILE4="steam_api64.dll"
FILE5="M-Track3r-Bridge32.exe"
FILE6="manual.html"
[SourceFiles]
SourceFiles0=$stage\
[SourceFiles0]
%FILE0%=
%FILE1%=
%FILE2%=
%FILE3%=
%FILE4%=
%FILE5%=
%FILE6%=
"@
$sedPath = Join-Path $PSScriptRoot 'mtrack3r.sed'
Set-Content $sedPath $sed -Encoding ASCII
Start-Process iexpress.exe -ArgumentList "/N $sedPath" -Wait
$t = 0; while (-not (Test-Path $out) -and $t -lt 60) { Start-Sleep 1; $t++ }
Start-Sleep 2
Remove-Item $stage -Recurse -Force
if (Test-Path $out) { Get-Item $out | Select-Object Name, Length } else { throw 'IExpress did not produce the installer' }
