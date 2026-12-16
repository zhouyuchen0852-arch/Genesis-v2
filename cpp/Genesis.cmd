@echo off
setlocal
cd /d "%~dp0"
if not exist "bin\Genesis.exe" (
    mingw32-make -j4 all
    if errorlevel 1 (
        echo Build failed. Please check MinGW-w64 and mingw32-make.
        pause
        exit /b 1
    )
)
start "" "bin\Genesis.exe"
