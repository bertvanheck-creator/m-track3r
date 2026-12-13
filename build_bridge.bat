@echo off
rem Builds the 32-bit helper that hosts 32-bit VST2 plug-ins (plus a tiny 32-bit test plug-in for the self-test).
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul
cd /d %~dp0
if not exist build\bridge32 mkdir build\bridge32
if not exist build\TrackerDAW_artefacts\Release mkdir build\TrackerDAW_artefacts\Release
rem the version resource of the helper (company, description, version of version.txt): an exe with a real name looks less like an anonymous binary to Windows and to antivirus programs
for /f "usebackq tokens=1-3 delims=.-" %%a in ("version.txt") do (set VMAJ=%%a& set VMIN=%%b& set VPAT=%%c)
rc /nologo /dV_MAJ=%VMAJ% /dV_MIN=%VMIN% /dV_PAT=%VPAT% /fo build\bridge32\bridge32.res Source\Bridge32\bridge32.rc || exit /b 1
cl /nologo /O2 /MT /EHsc /DNDEBUG /Fo:build\bridge32\ /Fe:build\TrackerDAW_artefacts\Release\M-Track3r-Bridge32.exe Source\Bridge32\bridge32.cpp /link /SUBSYSTEM:WINDOWS user32.lib shell32.lib build\bridge32\bridge32.res || exit /b 1
cl /nologo /O2 /MT /LD /Fo:build\bridge32\ /Fe:build\TrackerDAW_artefacts\Release\test32.dll Source\Bridge32\testvst32.cpp /link user32.lib || exit /b 1
