# Linux/macOS convenience (Windows: use build.bat)
SRC := src/main.cpp src/types.cpp $(wildcard src/dsa/*.cpp src/infra/*.cpp src/managers/*.cpp src/api/*.cpp)
bin/velora_server: $(SRC) $(wildcard src/*.h src/*/*.h)
	@mkdir -p bin
	g++ -std=c++17 -O2 -Wall -Wextra -Isrc -o $@ $(SRC) -pthread
dsa_tests:
	@mkdir -p bin
	g++ -std=c++17 -O2 -Wall -Wextra -Isrc -o bin/dsa_tests tests/dsa_tests.cpp src/types.cpp src/dsa/*.cpp src/infra/security.cpp src/infra/crypto.cpp src/infra/utils.cpp && bin/dsa_tests
test: bin/velora_server dsa_tests
	python3 tests/run_api_tests.py
