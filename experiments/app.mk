# Shared build for the two optional Seed3 apps. Use the same libDaisy as the
# TONE3000 integration, which is pinned by the v0.0.2 submodule.
LIBDAISY_DIR ?= ../../t3k-diy-pedal/libDaisy
SYSTEM_FILES_DIR = $(LIBDAISY_DIR)/core
INSTALLER = ../../firmware/installer
CPP_SOURCES = main.cpp
APP_TYPE = BOOT_SRAM
OPT = -O3
C_INCLUDES += -I$(INSTALLER)
include $(SYSTEM_FILES_DIR)/Makefile

HOST_CXX ?= g++
.PHONY: check
check: all
	python3 ../verify.py $(BUILD_DIR)/$(TARGET).bin "$(APP_NAME)"
	$(HOST_CXX) -std=c++17 -O3 -Wall -Wextra $(DSP_INCLUDES) test.cpp -o $(BUILD_DIR)/test
	$(BUILD_DIR)/test
