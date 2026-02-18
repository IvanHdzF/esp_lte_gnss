# Makefile — evt_bus

BUILD_DIR   ?= build
BUILD_TYPE  ?= Debug

# If Ninja exists, use it. Otherwise fallback to Unix Makefiles.
ifeq ($(shell which ninja 2>/dev/null),)
GENERATOR ?= Unix Makefiles
else
GENERATOR ?= Ninja
endif


CMAKE_ARGS  ?=

# FreeRTOS port
FREERTOS_INC ?=
FREERTOS_CFG ?=

.PHONY: all configure build test clean rebuild

all: build

configure:
	cmake -S . -B $(BUILD_DIR) -G "$(GENERATOR)" -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) $(CMAKE_ARGS)

build: configure
	cmake --build $(BUILD_DIR)

test:
	cmake -S . -B $(BUILD_DIR) -G "$(GENERATOR)" -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) \
	-DAT_BUILD_TESTS=ON \
		$(CMAKE_ARGS)
	cmake --build $(BUILD_DIR)
	cd $(BUILD_DIR) && ctest --output-on-failure



clean:
	rm -rf $(BUILD_DIR)

rebuild: clean build