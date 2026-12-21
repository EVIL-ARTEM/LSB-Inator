# GNU Make entry point. CMake is the single source list on both platforms.
BUILD_DIR ?= build
JOBS ?= 4
CMAKE ?= cmake
CTEST ?= ctest
CMAKE_FLAGS ?=

.PHONY: all configure gui cli test clean
all: configure
	$(CMAKE) --build "$(BUILD_DIR)" --parallel $(JOBS)
configure:
	$(CMAKE) -S . -B "$(BUILD_DIR)" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON $(CMAKE_FLAGS)
gui: configure
	$(CMAKE) --build "$(BUILD_DIR)" --target LSB-Inator --parallel $(JOBS)
cli: configure
	$(CMAKE) --build "$(BUILD_DIR)" --target LSB-Inator-CLI --parallel $(JOBS)
test: all
	cd "$(BUILD_DIR)" && $(CTEST) --output-on-failure
clean:
	$(CMAKE) --build "$(BUILD_DIR)" --target clean
