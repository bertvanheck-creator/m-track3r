# Code signing M-Track3r (so Windows does not call it unsafe)

## What the warning is, and what removes it

When someone downloads `M-Track3r-x.y.z-Setup.exe` and starts it, Windows SmartScreen shows
**"Windows protected your PC - Unknown publisher"** (and Defender or another antivirus may complain too) because

1. the file has **no digital signature**, so Windows does not know who made it, and
2. a new file nobody has downloaded before has **no reputation**.

Only a signature from a certificate authority fixes (1), and a signed file builds the reputation for (2) as people download it.
Nothing inside an installer can replace that. What the installer itself can do is not *look* like malware, and that is done since 0.3.134:

* the setup is a normal **Inno Setup** program (no hidden PowerShell with `-ExecutionPolicy Bypass`, no `cmd /c timeout ... del` uninstaller),
  per user (no administrator rights), with a real uninstaller in Settings > Apps,
* `M-Track3r.exe` and `M-Track3r-Bridge32.exe` carry a proper version resource (name, description, version) instead of "yourcompany" / "0.3.3".

## What you need: a code-signing certificate

Pick one (check the current prices and rules yourself; they change):

| Route | Notes |
|---|---|
| **Microsoft Artifact Signing** (the former *Azure Trusted Signing*) | Monthly fee, cloud signing, no USB token; Microsoft validates your identity. Only some countries / account types are accepted, check eligibility. Signatures made with it are trusted by SmartScreen quickly. |
| **OV / EV certificate** from Sectigo, DigiCert, SSL.com, Certum, ... | Since 2023 the private key must be on a hardware token (USB) or in the CA's cloud HSM, so there is no `.pfx` to download. EV usually earns SmartScreen trust faster than OV. Certum has cheaper certificates for open-source projects. |
| **SignPath Foundation** | Free signing for open-source projects only. |
| **Microsoft Store (MSIX)** | The Store signs the package for you: no SmartScreen warning at all. One-time developer fee; the app must be packaged as MSIX. |
| **Steam / itch.io** | The platform is the trusted source (the app already uses `steam_api64.dll`). |

The name on the certificate is the **publisher** Windows shows. Put the same name in `APP_COMPANY` (CMakeLists.txt) and in `#define Company`
(installer\M-Track3r.iss) so the file properties match.

## Using the certificate here

`installer\build_installer.ps1` signs `M-Track3r.exe`, `M-Track3r-Bridge32.exe`, the uninstaller and the Setup exe (SHA-256, with a timestamp so the
signature stays valid after the certificate expires) as soon as one of these **environment variables** is set. No secret is kept in the project.

```powershell
# a certificate in the Windows certificate store (also an OV/EV certificate on a USB token that is plugged in)
setx MTRACK3R_SIGN_THUMBPRINT "<SHA1 thumbprint of the certificate>"

# or a .pfx file
setx MTRACK3R_SIGN_PFX "C:\keys\mtrack3r.pfx"
setx MTRACK3R_SIGN_PFX_PASSWORD "..."

# or Microsoft Artifact Signing (Azure Trusted Signing): the dlib from the "Microsoft.ArtifactSigning.Client" / "Microsoft.Trusted.Signing.Client" NuGet package and your metadata file
setx MTRACK3R_SIGN_AZURE_DLIB "C:\tools\azsign\bin\x64\Azure.CodeSigning.Dlib.dll"
setx MTRACK3R_SIGN_AZURE_METADATA "C:\tools\azsign\metadata.json"
```

(open a new terminal afterwards; `MTRACK3R_SIGN_TIMESTAMP` overrides the timestamp server)

Then run the usual `build.bat` and `installer\build_installer.ps1`; it says `signed and verified` per file and prints the signature status of the Setup exe.
`build_installer.ps1 -RequireSigning` stops with an error if no certificate is configured (for a release build).
`installer\sign.ps1 -Files a.exe,b.exe` signs any file by hand.

## After the first signed release

* Reputation builds with downloads. A new certificate can still show the warning for the first days or weeks (EV and Artifact Signing usually less).
* If an antivirus flags a signed file anyway, send it as a false positive: Microsoft Defender https://www.microsoft.com/wdsi/filesubmission ,
  and the vendor's own submission page for the others.
* Always sign the **final** file and do not re-pack it afterwards (every change of the bytes after signing breaks the signature).
