@echo off
set "SCRIPT_DIR=%~dp0"
set "PATH=%SCRIPT_DIR%toolchain\w64devkit\bin;%PATH%"
echo [TEST] Building waiting queue tests...
gcc -Wall -Wextra -std=c11 -O2 -Iinclude -Ilib tests\test_queue.c src\parking.c src\utils.c src\queue.c -o test_queue.exe
if %ERRORLEVEL% neq 0 exit /b %ERRORLEVEL%
echo [TEST] Running waiting queue tests...
test_queue.exe
