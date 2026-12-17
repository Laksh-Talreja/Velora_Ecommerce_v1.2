@echo off
REM Starts Velora. Open http://localhost:8080/ in your browser.
cd /d "%~dp0"
if not exist bin\velora_server.exe ( echo Run build.bat first. & exit /b 1 )
bin\velora_server.exe
