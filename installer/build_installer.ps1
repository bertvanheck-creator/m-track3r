# Builds M-Track3r-<version>-Setup.exe with Inno Setup 6 (0.3.134; before that IExpress + PowerShell, see installer\old_iexpress). The version comes from ..\version.txt.
# Needs Inno Setup 6 (https://jrsoftware.org/isinfo.php): ISCC.exe on the PATH or in %LOCALAPPDATA%\Programs\Inno Setup 6 / Program Files.
# Signing (installer\sign.ps1, see installer\SIGNING.md): when a certificate is configured through the MTRACK3R_SIGN_* environment variables, M-Track3r.exe, the 32-bit bridge,
# the uninstaller and the Setup exe are all signed. Without one the files are built unsigned and a warning says so. -RequireSigning turns that into an error.
#   -TestMode  builds a throw-away copy ("M-Track3r Test", other id / file type / registry names) into -OutDir, to try install, upgrade and uninstall without touching a real install.
param([switch]$RequireSigning, [switch]$TestMode, [string]$OutDir = '')
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
if (-not $OutDir) { $OutDir = $root }
$version = (Get-Content (Join-Path $root 'version.txt') -Raw).Trim()          # e.g. 0.3.134
$pretty  = $version -replace '-beta(\d+)', ' beta $1'
$numeric = $version -replace '-.*', ''                                        # e.g. 0.3.134
$exe  = Join-Path $root 'build\TrackerDAW_artefacts\Release\M-Track3r.exe'
if (-not (Test-Path $exe)) { throw "Build the app first: $exe not found" }

$iscc = $null
$c = Get-Command ISCC.exe -ErrorAction SilentlyContinue
if ($c) { $iscc = $c.Source }
foreach ($p in @("$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe", "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe", "$env:ProgramFiles\Inno Setup 6\ISCC.exe")) { if (-not $iscc -and (Test-Path $p)) { $iscc = $p } }
if (-not $iscc) { throw 'Inno Setup 6 not found (ISCC.exe). Install it from https://jrsoftware.org/isdl.php (per user is fine).' }

$haveCert = [bool]($env:MTRACK3R_SIGN_THUMBPRINT -or $env:MTRACK3R_SIGN_PFX -or $env:MTRACK3R_SIGN_AZURE_METADATA)
$signScript = Join-Path $PSScriptRoot 'sign.ps1'
if ($RequireSigning -and -not $haveCert) { throw 'Signing is required but no certificate is configured (see installer\SIGNING.md)' }

$stage = Join-Path $PSScriptRoot 'stage'
Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory $stage | Out-Null
Copy-Item (Join-Path $root 'third_party\steam\steam_api64.dll') $stage -ErrorAction Stop
Copy-Item (Join-Path $root 'build\TrackerDAW_artefacts\Release\M-Track3r-Bridge32.exe') $stage -ErrorAction Stop
Copy-Item $exe, "$PSScriptRoot\README.txt" $stage
# the licences of the third-party software (also built into the program: Help > About M-Track3r and licences); made by tools\make_notices.py
Copy-Item (Join-Path $root 'assets\THIRD_PARTY_NOTICES.txt') $stage -ErrorAction Stop
# the instruction manual (Help > Instruction manual): one self-contained HTML file, rebuilt here so its version number is right
& (Join-Path $root 'manual\build_manual.ps1') | Out-Null
Copy-Item (Join-Path $root 'manual\manual.html') $stage -ErrorAction Stop
(Get-Content "$stage\README.txt" -Raw) -replace '^M-Track3r - .*', "M-Track3r - $pretty" | Set-Content "$stage\README.txt" -Encoding UTF8

# sign the program files first: they are what gets installed
if ($haveCert) { & $signScript -Files "$stage\M-Track3r.exe", "$stage\M-Track3r-Bridge32.exe" -Require }
else { Write-Warning 'No code-signing certificate configured: the installer and the program will be UNSIGNED, so Windows SmartScreen shows "Unknown publisher". See installer\SIGNING.md.' }

$base = if ($TestMode) { 'M-Track3r Test' } else { 'M-Track3r' }
$out = Join-Path $OutDir "$base-$version-Setup.exe"
New-Item -ItemType Directory -Force $OutDir | Out-Null
Remove-Item $out -Force -ErrorAction SilentlyContinue
$isccArgs = @("/DAppVer=$version", "/DAppNum=$numeric", "/DStageDir=$stage", "/DOutDir=$OutDir", '/Q')
if ($TestMode) { $isccArgs += '/DTestMode=1' }
if ($haveCert) { $isccArgs += @('/DSign=1', "/Smtrack3r=powershell.exe -NoProfile -ExecutionPolicy Bypass -File `$q$signScript`$q -Files `$f -Require") }
$isccArgs += (Join-Path $PSScriptRoot 'M-Track3r.iss')
& $iscc @isccArgs
if ($LASTEXITCODE -ne 0) { throw "Inno Setup failed (exit $LASTEXITCODE)" }
Remove-Item $stage -Recurse -Force
if (-not (Test-Path $out)) { throw 'Inno Setup did not produce the installer' }
$sig = (Get-AuthenticodeSignature $out).Status
Write-Host "signature of the Setup exe: $sig"
Get-Item $out | Select-Object Name, Length
