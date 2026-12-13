# Builds manual\manual.html (one self-contained file: the pictures are embedded) from manual.src.html + img\*.png,
# and copies it next to the built exe so Help > Instruction manual finds it.
#
# The pictures come from the app itself:  M-Track3r.exe --manual-shots <this folder>\img
# (Aurora theme, maximised window size; the app quits when it is done). The picture of the indexed sample library needs a
# folder of samples: python make_demo_library.py <folder>  makes a small made-up one (no personal files in the picture), then
# M-Track3r.exe --manual-shots <this folder>\img --lib-root <folder>.
$here = $PSScriptRoot
$root = Split-Path $here -Parent
$src  = Get-Content (Join-Path $here 'manual.src.html') -Raw -Encoding UTF8
$missing = @()
# smaller copies of the pictures (img\webp, pack_pictures.py): made with the first Python that has Pillow; without one the PNG files are embedded
$oldPref = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
foreach ($py in @("$env:LOCALAPPDATA\Programs\Python\Python310\python.exe", 'python')) {
    if (-not (Get-Command $py -ErrorAction SilentlyContinue)) { continue }
    & $py -c "import importlib.util, sys; sys.exit(0 if importlib.util.find_spec('PIL') else 1)"
    if ($LASTEXITCODE -eq 0) { & $py (Join-Path $here 'pack_pictures.py') | Out-Null; break }
}
$ErrorActionPreference = $oldPref
$html = [regex]::Replace($src, 'src="img/([A-Za-z0-9_]+\.png)"', {
    param($m)
    $file = Join-Path $here ("img\" + $m.Groups[1].Value)
    if (-not (Test-Path $file)) { $script:missing += $m.Groups[1].Value; return $m.Value }
    $webp = Join-Path $here ("img\webp\" + ($m.Groups[1].Value -replace '\.png$', '.webp'))
    if ((Test-Path $webp) -and (Get-Item $webp).LastWriteTime -ge (Get-Item $file).LastWriteTime) { return 'src="data:image/webp;base64,' + [Convert]::ToBase64String([IO.File]::ReadAllBytes($webp)) + '"' }
    'src="data:image/png;base64,' + [Convert]::ToBase64String([IO.File]::ReadAllBytes($file)) + '"'
})
if ($missing.Count -gt 0) { throw "Pictures missing in manual\img: $($missing -join ', ')" }
$version = (Get-Content (Join-Path $root 'version.txt') -Raw).Trim()
$html = $html.Replace('<span>Instruction manual</span>', "<span>Instruction manual &middot; version $version</span>")
$out = Join-Path $here 'manual.html'
[IO.File]::WriteAllText($out, $html, (New-Object System.Text.UTF8Encoding $false))
$rel = Join-Path $root 'build\TrackerDAW_artefacts\Release'
if (Test-Path $rel) { Copy-Item $out $rel -Force }
Get-Item $out | Select-Object Name, Length
