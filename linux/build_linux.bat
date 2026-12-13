@echo off
rem Builds the Linux version on this Windows PC. First time: pip install --no-deps --target linux\toolchain\zig ziglang, then python -I linux\fetch_sysroot.py
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d %~dp0..
set ZIG_GLOBAL_CACHE_DIR=%~dp0toolchain\cache
set ZIG_LOCAL_CACHE_DIR=%~dp0toolchain\cache
cmake -S . -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="%~dp0zig-linux.cmake" -DFETCHCONTENT_SOURCE_DIR_JUCE="%CD%\build\_deps\juce-src" || exit /b 1
cmake --build build-linux -- -k 0 || exit /b 1
