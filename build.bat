@echo off
REM Builds velora_server.exe with MinGW-w64 (g++ 9 or newer, POSIX-threads variant).
setlocal enabledelayedexpansion
cd /d "%~dp0"
where g++ >nul 2>nul
if errorlevel 1 ( echo g++ was not found. Install MinGW-w64 ^(MSYS2 or WinLibs, posix threads^) and add its bin folder to PATH. & exit /b 1 )
if not exist bin mkdir bin
set FILES=
for %%f in (src\*.cpp src\dsa\*.cpp src\infra\*.cpp src\managers\*.cpp src\api\*.cpp) do set FILES=!FILES! %%f
echo Compiling...
g++ -std=c++17 -O2 -Wall -Wextra -Isrc -o bin\velora_server.exe !FILES! -lws2_32 -lbcrypt -pthread
if errorlevel 1 ( echo BUILD FAILED & exit /b 1 )
echo.
echo Build OK: bin\velora_server.exe
echo Next: bin\velora_server.exe --setup-admin   then   run.bat
