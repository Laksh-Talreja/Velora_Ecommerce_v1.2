@echo off
cd /d "%~dp0"
if not exist bin mkdir bin
g++ -std=c++17 -O2 -Wall -Wextra -Isrc -o bin\dsa_tests.exe tests\dsa_tests.cpp src\types.cpp src\dsa\*.cpp src\infra\security.cpp src\infra\crypto.cpp src\infra\utils.cpp -lbcrypt
bin\dsa_tests.exe
