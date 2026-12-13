@echo off
rem Stands in for pkg-config, which Windows does not have: it knows no packages (linux\deps.cmake names the libraries)
if "%1"=="--version" (echo 0.29.2& exit /b 0)
exit /b 1
