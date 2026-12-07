TARGET_BASE := Girigara-Inmon-Shadow-Michelle
SRC         := GirigaraInmonShadowMichelle.cpp
HDR         := GirigaraInmonShadowMichelle.hpp
TOOL_NAME   := $(notdir $(CURDIR))
BUILD_DIR   ?= ../../build/tool-chine/$(TOOL_NAME)

CXX_COMMON_FLAGS := -std=c++23 -O2 -Wall -Wextra -Wpedantic
SHARED_FLAGS     := -shared -DGIRIGARA_BUILD_SHARED

# ==============================================================================
# 1. Linux 原生編譯 (Fedora)
# ==============================================================================
LINUX_CXX        := g++
LINUX_OUT        := $(BUILD_DIR)/linux/$(TARGET_BASE)
LINUX_SO_OUT     := $(BUILD_DIR)/linux/lib$(TARGET_BASE).so
LINUX_LDFLAGS    := -lssl -lcrypto -lminiz

# ==============================================================================
# 2. Windows 原生編譯 (MinGW-w64 UCRT)
# ==============================================================================
WIN64_SYSROOT    ?= $(if $(CXX_PATH),$(subst \,/,$(CXX_PATH))/x86-64,)
WIN64_INC_FLAGS  := $(if $(WIN64_SYSROOT),-I"$(WIN64_SYSROOT)/include")
WIN64_LIB_FLAGS  := $(if $(WIN64_SYSROOT),-L"$(WIN64_SYSROOT)/lib")
WIN64_CXX        := g++
WIN64_OUT        := $(BUILD_DIR)/win64/$(TARGET_BASE).exe
WIN64_DLL_OUT    := $(BUILD_DIR)/win64/$(TARGET_BASE).dll
WIN64_IMPLIB_OUT := $(BUILD_DIR)/win64/lib$(TARGET_BASE).dll.a
WIN64_LDFLAGS    := $(WIN64_LIB_FLAGS) -lssl -lcrypto -lminiz -lws2_32 -lcrypt32 -static-libgcc -static-libstdc++

# ==============================================================================
# 3. Linux 交叉編譯 Windows (Fedora mingw64-openssl)
# ==============================================================================
CROSS_CXX        := x86_64-w64-mingw32-g++
CROSS_OUT        := $(BUILD_DIR)/win64-cross/$(TARGET_BASE).exe
CROSS_DLL_OUT    := $(BUILD_DIR)/win64-cross/$(TARGET_BASE).dll
CROSS_IMPLIB_OUT := $(BUILD_DIR)/win64-cross/lib$(TARGET_BASE).dll.a
CROSS_LDFLAGS    := -lssl -lcrypto -lminiz -lws2_32 -lcrypt32 -static-libgcc -static-libstdc++

.PHONY: all linux linux-shared linux-all \
        win64 win64-shared win64-all \
        win64-cross win64-cross-shared win64-cross-all \
        clean

# 預設編譯 Linux 執行檔 + 動態庫
all: linux-all

# --- Linux Targets ---
linux: $(LINUX_OUT)
linux-shared: $(LINUX_SO_OUT)
linux-all: $(LINUX_OUT) $(LINUX_SO_OUT)

$(LINUX_OUT): $(SRC) $(HDR)
	@mkdir -p $(dir $@)
	$(LINUX_CXX) $(CXX_COMMON_FLAGS) $(SRC) -o $@ $(LINUX_LDFLAGS)

$(LINUX_SO_OUT): $(SRC) $(HDR)
	@mkdir -p $(dir $@)
	$(LINUX_CXX) $(CXX_COMMON_FLAGS) -fPIC $(SHARED_FLAGS) -fvisibility=hidden -fvisibility-inlines-hidden $(SRC) -o $@ $(LINUX_LDFLAGS)

# --- Windows Native Targets ---
win64: $(WIN64_OUT)
win64-shared: $(WIN64_DLL_OUT)
win64-all: $(WIN64_OUT) $(WIN64_DLL_OUT)

$(WIN64_OUT): $(SRC) $(HDR)
ifeq ($(OS),Windows_NT)
	@if not exist "$(subst /,\,$(dir $@))" mkdir "$(subst /,\,$(dir $@))"
else
	@mkdir -p $(dir $@)
endif
	$(WIN64_CXX) $(CXX_COMMON_FLAGS) $(WIN64_INC_FLAGS) $(SRC) -o $@ $(WIN64_LDFLAGS)

$(WIN64_DLL_OUT): $(SRC) $(HDR)
ifeq ($(OS),Windows_NT)
	@if not exist "$(subst /,\,$(dir $@))" mkdir "$(subst /,\,$(dir $@))"
else
	@mkdir -p $(dir $@)
endif
	$(WIN64_CXX) $(CXX_COMMON_FLAGS) $(WIN64_INC_FLAGS) $(SHARED_FLAGS) -fvisibility=hidden -fvisibility-inlines-hidden $(SRC) -o $@ -Wl,--out-implib,$(WIN64_IMPLIB_OUT) $(WIN64_LDFLAGS)

# --- Linux Cross-Compile Windows Targets ---
win64-cross: $(CROSS_OUT)
win64-cross-shared: $(CROSS_DLL_OUT)
win64-cross-all: $(CROSS_OUT) $(CROSS_DLL_OUT)

$(CROSS_OUT): $(SRC) $(HDR)
	@mkdir -p $(dir $@)
	$(CROSS_CXX) $(CXX_COMMON_FLAGS) $(SRC) -o $@ $(CROSS_LDFLAGS)

$(CROSS_DLL_OUT): $(SRC) $(HDR)
	@mkdir -p $(dir $@)
	$(CROSS_CXX) $(CXX_COMMON_FLAGS) $(SHARED_FLAGS) -fvisibility=hidden -fvisibility-inlines-hidden $(SRC) -o $@ -Wl,--out-implib,$(CROSS_IMPLIB_OUT) $(CROSS_LDFLAGS)

clean:
	rm -rf $(BUILD_DIR)
