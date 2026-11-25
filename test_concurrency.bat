@echo off
set "SCRIPT_DIR=%~dp0"
set "PATH=%SCRIPT_DIR%toolchain\w64devkit\bin;%PATH%"

echo [TEST] Building Phase 4 concurrency stress test...
gcc -Wall -Wextra -std=c11 -D_XOPEN_SOURCE=700 -Iinclude tests\test_concurrency.c src\parking.c src\utils.c -o test_concurrency.exe -pthread
if errorlevel 1 (
  echo [TEST] BUILD FAILED
  exit /b %ERRORLEVEL%
)

echo [TEST] Running 100-callers / 1-slot stress test...
test_concurrency.exe
set RESULT=%ERRORLEVEL%
del /Q test_concurrency.exe 2>nul
exit /b %RESULT%
