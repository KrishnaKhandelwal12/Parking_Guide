@echo off
set "SCRIPT_DIR=%~dp0"
set "PATH=%SCRIPT_DIR%toolchain\w64devkit\bin;%PATH%"

echo [BUILD] Compiling Smart Campus Parking C Backend...
gcc -Wall -Wextra -std=c11 -O2 -Iinclude -Ilib src\main.c src\server.c src\parking.c src\utils.c src\persistence.c src\queue.c lib\mongoose.c -o parking_server.exe -lws2_32
if %ERRORLEVEL% equ 0 (
    echo [BUILD] SUCCESS! parking_server.exe generated successfully.
) else (
    echo [BUILD] FAILED with error code %ERRORLEVEL%
    exit /b %ERRORLEVEL%
)
