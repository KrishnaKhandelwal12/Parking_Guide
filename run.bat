@echo off
set "SCRIPT_DIR=%~dp0"
set "PATH=%SCRIPT_DIR%toolchain\w64devkit\bin;%PATH%"

echo [RUN] Starting Smart Campus Parking Server on http://127.0.0.1:8080 ...
parking_server.exe 8080
