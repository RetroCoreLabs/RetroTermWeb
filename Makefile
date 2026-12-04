.PHONY: all build test test-ui test-e2e test-all run serve clean typecheck
.PHONY: c c-test c-release c-sanitize c-clean install

# The C library and its programs in c/ are built with CMake, each kind of build in its own folder.
# The full path: GNU Make 4.3 runs a plain "cmake" itself, without the shell, and then takes a
# folder named cmake on PATH (the Emscripten SDK has one) for the program.
CMAKE ?= $(shell command -v cmake)
C_JOBS := $(shell nproc 2>/dev/null || echo 4)
C_BUILD_DEBUG = c/build
C_BUILD_RELEASE = c/build-release
C_BUILD_SANITIZE = c/build-sanitize
PREFIX ?= /usr/local

all: build

build:
	npm run build

run: build
	npm test

serve: build
	@echo "Starting demo server at http://localhost:3000"
	node demo/serve.mjs

test:
	npm test

test-ui:
	npm run test:ui

test-e2e:
	npm run test:e2e

test-all:
	npm run test:all

typecheck:
	npm run typecheck

clean:
	npm run clean

# C library: debug build
c:
	$(CMAKE) -S c -B $(C_BUILD_DEBUG) -DCMAKE_BUILD_TYPE=Debug
	$(CMAKE) --build $(C_BUILD_DEBUG) -- -j$(C_JOBS)

# C library: debug build and all its tests
c-test: c
	cd $(C_BUILD_DEBUG) && ctest --output-on-failure </dev/null

c-release:
	$(CMAKE) -S c -B $(C_BUILD_RELEASE) -DCMAKE_BUILD_TYPE=Release
	$(CMAKE) --build $(C_BUILD_RELEASE) -- -j$(C_JOBS)

# C library with the address and undefined behaviour sanitizers, and all its tests.
# c/README.md says which two tests fail in this build, and why.
c-sanitize:
	$(CMAKE) -S c -B $(C_BUILD_SANITIZE) -DCMAKE_BUILD_TYPE=Debug -DRT_SANITIZE=ON
	$(CMAKE) --build $(C_BUILD_SANITIZE) -- -j$(C_JOBS)
	cd $(C_BUILD_SANITIZE) && ctest --output-on-failure </dev/null

# Removes only the three build folders named above.
c-clean:
	rm -rf $(C_BUILD_DEBUG) $(C_BUILD_RELEASE) $(C_BUILD_SANITIZE)

# The release build of the programs ndterm and ndtermx, copied to $(PREFIX)/bin. Only the
# programs: no library, no headers. /usr/local/bin belongs to root, so run it as
# "sudo make install", or "make install PREFIX=$$HOME/.local" for a folder of one's own.
install: c-release
	$(CMAKE) --install $(C_BUILD_RELEASE) --component programs --prefix $(PREFIX)
