#!/bin/sh
# Linux/macOS build (used for testing). Windows users: run build.bat.
cd "$(dirname "$0")" || exit 1
mkdir -p bin
g++ -std=c++17 -O2 -Wall -Wextra -Isrc -o bin/velora_server src/main.cpp src/types.cpp src/dsa/*.cpp src/infra/*.cpp src/managers/*.cpp src/api/*.cpp -pthread
