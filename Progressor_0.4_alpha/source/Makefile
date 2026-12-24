# make            for this computer, in build/native
# make test       and runs the tests
# make arm64      for the MPC Sample, in build/arm64. The released file is made with Zig, for an old glibc:
#   make arm64 ARM_CXX="python3 -m ziglang c++ -target aarch64-linux-gnu.2.17"
# nodelete: the C++ runtime inside leaves exit handlers behind, so an unloaded library would crash its host on exit.
CXX ?= g++
ARM_CXX ?= aarch64-linux-gnu-g++ -static-libstdc++ -static-libgcc
ARM_FLAGS ?=
FLAGS = -std=c++17 -O2 -fPIC -shared -fvisibility=hidden -Wl,-z,nodelete -Wall -Wextra -Iinclude -Ithird_party
GENERATED = src/factory_presets.h
SOURCES = src/progressor.cpp $(wildcard src/*.h) $(GENERATED)

native: build/native/Progressor.clap
arm64: build/arm64/Progressor.clap
$(GENERATED): presets/factory.txt tools/embed_presets.py
	python3 tools/embed_presets.py $< $@
build/native/Progressor.clap: $(SOURCES)
	mkdir -p build/native
	$(CXX) $(FLAGS) src/progressor.cpp -o $@ -pthread
build/arm64/Progressor.clap: $(SOURCES)
	mkdir -p build/arm64
	$(ARM_CXX) $(FLAGS) $(ARM_FLAGS) src/progressor.cpp -o $@ -pthread -s
build/test: tests/test.cpp $(SOURCES)
	mkdir -p build
	$(CXX) -std=c++17 -O1 -g -Iinclude -Ithird_party tests/test.cpp -ldl -pthread -o $@
test: build/native/Progressor.clap build/test
	./build/test build/native/Progressor.clap
.PHONY: native arm64 test
