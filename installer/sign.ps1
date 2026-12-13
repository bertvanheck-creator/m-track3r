# Code-signs files with Authenticode (0.3.134). Used by build_installer.ps1 for M-Track3r.exe, the 32-bit bridge and the Setup exe.
#
# WHY: an unsigned download makes Windows SmartScreen say "Windows protected your PC - Unknown publisher" and makes antivirus programs
# distrust it. A signature from a certificate authority gives the file a named publisher and lets it build a reputation. Nothing else
# in the installer can replace that. How to get a certificate: see installer\SIGNING.md.
#
# The certificate is chosen with environment variables (nothing secret is kept in the project); the first one that is set wins:
#   MTRACK3R_SIGN_AZURE_METADATA  path of the metadata .json of Azure Trusted Signing (Artifact Signing) + MTRACK3R_SIGN_AZURE_DLIB = path of Azure.CodeSigning.Dlib.dll
#   MTRACK3R_SIGN_THUMBPRINT      SHA1 thumbprint of a certificate in the Windows certificate store (also an EV / OV certificate on a USB token)
#   MTRACK3R_SIGN_PFX             path of a .pfx file (+ MTRACK3R_SIGN_PFX_PASSWORD)
#   MTRACK3R_SIGN_TIMESTAMP       timestamp server (default http://timestamp.digicert.com; Azure: http://timestamp.acs.microsoft.com)
# Without any of them the files are left unsigned and a warning is printed (use -Require to make that an error).
param(
    [Parameter(Mandatory = $true)][string[]]$Files,
    [string]$Description = 'M-Track3r',
    [switch]$Require
)
$ErrorActionPreference = 'Stop'

function Find-SignTool {
    $c = Get-Command signtool.exe -ErrorAction SilentlyContinue
    if ($c) { return $c.Source }
    $kits = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\bin'
    if (Test-Path $kits) {
        $hit = Get-ChildItem $kits -Recurse -Filter signtool.exe -ErrorAction SilentlyContinue | Where-Object { $_.FullName -match '\\x64\\' } | Sort-Object FullName -Descending | Select-Object -First 1
        if ($hit) { return $hit.FullName }
    }
    return $null
}

$azureMeta = $env:MTRACK3R_SIGN_AZURE_METADATA
$thumb     = $env:MTRACK3R_SIGN_THUMBPRINT
$pfx       = $env:MTRACK3R_SIGN_PFX
$ts        = if ($env:MTRACK3R_SIGN_TIMESTAMP) { $env:MTRACK3R_SIGN_TIMESTAMP } elseif ($azureMeta) { 'http://timestamp.acs.microsoft.com' } else { 'http://timestamp.digicert.com' }

if (-not ($azureMeta -or $thumb -or $pfx)) {
    $msg = "NOT SIGNED: no certificate configured (set MTRACK3R_SIGN_THUMBPRINT, MTRACK3R_SIGN_PFX or MTRACK3R_SIGN_AZURE_METADATA; see installer\SIGNING.md). Windows SmartScreen will warn about the unknown publisher."
    if ($Require) { throw $msg }
    Write-Warning $msg
    exit 0
}
$signtool = Find-SignTool
if (-not $signtool) { throw 'signtool.exe not found (it comes with the Windows SDK: Windows Kits\10\bin\<version>\x64\signtool.exe)' }

$common = @('sign', '/fd', 'SHA256', '/tr', $ts, '/td', 'SHA256', '/d', $Description)
if ($azureMeta) {
    if (-not $env:MTRACK3R_SIGN_AZURE_DLIB -or -not (Test-Path $env:MTRACK3R_SIGN_AZURE_DLIB)) { throw 'MTRACK3R_SIGN_AZURE_DLIB must point to Azure.CodeSigning.Dlib.dll' }
    $how = @('/dlib', $env:MTRACK3R_SIGN_AZURE_DLIB, '/dmdf', $azureMeta)
}
elseif ($thumb) { $how = @('/sha1', $thumb) }
else {
    if (-not (Test-Path $pfx)) { throw "MTRACK3R_SIGN_PFX not found: $pfx" }
    $how = @('/f', $pfx)
    if ($env:MTRACK3R_SIGN_PFX_PASSWORD) { $how += @('/p', $env:MTRACK3R_SIGN_PFX_PASSWORD) }
}

foreach ($f in $Files) {
    if (-not (Test-Path $f)) { throw "file to sign not found: $f" }
    # a file that already has a signature (steam_api64.dll is signed by Valve) is left alone
    if ((Get-AuthenticodeSignature $f).Status -ne 'NotSigned') { Write-Host "already signed, left alone: $(Split-Path $f -Leaf)"; continue }
    & $signtool @common @how $f | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "signtool failed on $f (exit $LASTEXITCODE)" }
    & $signtool verify /pa /q $f
    if ($LASTEXITCODE -ne 0) { Write-Warning "signed, but Windows does not trust the signature of $(Split-Path $f -Leaf) on this PC (normal for a self-signed test certificate)" }
    else { Write-Host "signed and verified: $(Split-Path $f -Leaf)" }
}
