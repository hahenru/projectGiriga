# ==========================================
# Gomoku (com.hahenru.gomoku) - 獨立遊戲 Makefile
# 僅支援 Linux 與 Android，使用混合端引擎 libfanchfe.so
# 遊戲本體編譯為 libgame1.so（純 C++23 匯出，無 C ABI）
# ==========================================
PACKAGE_NAME    = com.hahenru.gomoku
ENGINE_ROOT     = ..
GAME_ASSETS_DIR = assets

GAME_LIB_SRC = \
	src/GomokuRules.cpp \
	src/GomokuBoardView.cpp \
	src/GomokuMenuScene.cpp \
	src/GomokuBoardScene.cpp \
	src/GomokuSettingsScene.cpp \
	src/GomokuLanSession.cpp \
	src/GomokuLanLobbyScene.cpp \
	src/GomokuPresidentialScene.cpp \
	src/GomokuGame.cpp

LAUNCHER_SRC = src/main.cpp

# ==========================================
# [1] Linux 建置設定 (build/linux/)
# ==========================================
LINUX_OUT_DIR      = build/linux
LINUX_OBJ_DIR      = $(LINUX_OUT_DIR)/obj
LINUX_LIB_TARGET   = $(LINUX_OUT_DIR)/libgame1.so
LINUX_BIN_TARGET   = $(LINUX_OUT_DIR)/gomoku
ENGINE_LINUX_LIB   = $(ENGINE_ROOT)/build/linux/libfanchfe.so

CXX      = g++
CXXFLAGS = -g -std=c++23 -MMD -MP -fPIC -DGOMOKU_BUILD_SHARED -DGIRIGARA_USE_SHARED \
           -I./include -I$(ENGINE_ROOT)/include \
           $(shell pkg-config --cflags freetype2 miniz vulkan 2>/dev/null)

LINUX_LIB_OBJS = $(patsubst src/%.cpp, $(LINUX_OBJ_DIR)/%.o, $(GAME_LIB_SRC))
LINUX_BIN_OBJS = $(patsubst src/%.cpp, $(LINUX_OBJ_DIR)/%.o, $(LAUNCHER_SRC))

LINUX_LIB_LDFLAGS = -shared -L$(ENGINE_ROOT)/build/linux -lfanchfe -Wl,-rpath,'$$ORIGIN'
LINUX_BIN_LDFLAGS = -L$(LINUX_OUT_DIR) -L$(ENGINE_ROOT)/build/linux -lgame1 -lfanchfe -Wl,-rpath,'$$ORIGIN'

# ==========================================
# [2] Android NDK 建置與測試簽名 APK 設定 (minSdk 33 / targetSdk 36, arm64-v8a)
# ==========================================
ifeq ($(OS),Windows_NT)
    ANDROID_HOME_NORM   := $(subst \,/,$(ANDROID_HOME))
    ANDROID_NDK_NORM    := $(subst \,/,$(ANDROID_NDK_HOME))
    ANDROID_HOME        := $(if $(wildcard $(ANDROID_HOME_NORM)/ndk/*),$(ANDROID_HOME_NORM),$(subst \,/,$(LOCALAPPDATA))/Android/Sdk)
    ANDROID_NDK_HOME    := $(if $(wildcard $(ANDROID_NDK_NORM)/toolchains),$(ANDROID_NDK_NORM),$(firstword $(wildcard $(ANDROID_HOME)/ndk/*)))
    ANDROID_BUILD_TOOLS := $(if $(wildcard $(subst \,/,$(ANDROID_BUILD_TOOLS))/aapt2*),$(subst \,/,$(ANDROID_BUILD_TOOLS)),$(firstword $(wildcard $(ANDROID_HOME)/build-tools/*)))
    ANDROID_SYSROOT     ?= $(if $(CXX_PATH),$(subst \,/,$(CXX_PATH))/arm-v8a,$(subst \,/,$(USERPROFILE))/Android/sysroot-arm64)
    ANDROID_HOST_TAG     = windows-x86_64
    ANDROID_CXX_EXT      = .cmd
else
    ANDROID_HOME        := $(if $(wildcard $(ANDROID_HOME)/ndk/*),$(ANDROID_HOME),$(HOME)/Android/Sdk)
    ANDROID_NDK_HOME    := $(if $(wildcard $(ANDROID_NDK_HOME)/toolchains),$(ANDROID_NDK_HOME),$(firstword $(wildcard $(ANDROID_HOME)/ndk/*)))
    ANDROID_BUILD_TOOLS := $(if $(wildcard $(ANDROID_BUILD_TOOLS)/aapt2),$(ANDROID_BUILD_TOOLS),$(firstword $(wildcard $(ANDROID_HOME)/build-tools/*)))
    ANDROID_SYSROOT     ?= $(if $(CXX_PATH),$(CXX_PATH)/arm-v8a,$(HOME)/Android/sysroot-arm64)
    ANDROID_HOST_TAG     = linux-x86_64
    ANDROID_CXX_EXT      =
endif
ANDROID_PLATFORM    ?= $(ANDROID_HOME)/platforms/android-36/android.jar
ANDROID_ABI          = arm64-v8a
ANDROID_API_MIN      = 33
ANDROID_OUT_DIR      = build/android/$(ANDROID_ABI)
ANDROID_OBJ_DIR      = $(ANDROID_OUT_DIR)/obj
ANDROID_LIB_TARGET   = $(ANDROID_OUT_DIR)/libgame1.so
ANDROID_APK_STAGE    = build/android/apk_stage
ANDROID_JAVA_CLASSES = build/android/java_classes
ANDROID_ASSETS_STAGE = build/android/assets_stage
ANDROID_KEYSTORE     = build/android/debug.p12
ANDROID_KEY_PASS    ?= android
ANDROID_KEY_SEED    ?= GomokuDebugSeed_2026
ANDROID_LINEAGE     ?=
ANDROID_APK_UNSIGNED = build/android/com.hahenru.gomoku-unsigned.apk
ANDROID_APK_ALIGNED  = build/android/com.hahenru.gomoku-aligned.apk
ANDROID_APK_SIGNED   = build/android/com.hahenru.gomoku-debug.apk
ENGINE_ANDROID_DIR  ?= $(ENGINE_ROOT)/build/AndroidSo/$(ANDROID_ABI)
ifeq ($(OS),Windows_NT)
    ANDROID_CXX      = "$(subst /,\,$(ANDROID_NDK_HOME)/toolchains/llvm/prebuilt/$(ANDROID_HOST_TAG)/bin/aarch64-linux-android$(ANDROID_API_MIN)-clang++$(ANDROID_CXX_EXT))"
    ANDROID_CC       = "$(subst /,\,$(ANDROID_NDK_HOME)/toolchains/llvm/prebuilt/$(ANDROID_HOST_TAG)/bin/aarch64-linux-android$(ANDROID_API_MIN)-clang$(ANDROID_CXX_EXT))"
    ANDROID_D8       = "$(subst /,\,$(ANDROID_BUILD_TOOLS)/d8.bat)"
    ANDROID_AAPT2    = "$(subst /,\,$(ANDROID_BUILD_TOOLS)/aapt2.exe)"
    ANDROID_MKDIR    = @if not exist "$(subst /,\,$(1))" mkdir "$(subst /,\,$(1))"
    MICHELLE_BIN     = $(ENGINE_ROOT)/build/tool-chine/Girigara-Inmon-Shadow-Michelle/win64/Girigara-Inmon-Shadow-Michelle.exe
    MICHELLE_CMD     = "$(subst /,\,$(MICHELLE_BIN))"
    MICHELLE_TARGET  = win64
else
    ANDROID_CXX      = $(ANDROID_NDK_HOME)/toolchains/llvm/prebuilt/$(ANDROID_HOST_TAG)/bin/aarch64-linux-android$(ANDROID_API_MIN)-clang++
    ANDROID_CC       = $(ANDROID_NDK_HOME)/toolchains/llvm/prebuilt/$(ANDROID_HOST_TAG)/bin/aarch64-linux-android$(ANDROID_API_MIN)-clang
    ANDROID_D8       = $(ANDROID_BUILD_TOOLS)/d8
    ANDROID_AAPT2    = $(ANDROID_BUILD_TOOLS)/aapt2
    ANDROID_MKDIR    = @mkdir -p $(1)
    MICHELLE_BIN     = $(ENGINE_ROOT)/build/tool-chine/Girigara-Inmon-Shadow-Michelle/linux/Girigara-Inmon-Shadow-Michelle
    MICHELLE_CMD     = $(MICHELLE_BIN)
    MICHELLE_TARGET  = linux
endif
ANDROID_LIBCPP_SO    = $(ANDROID_NDK_HOME)/toolchains/llvm/prebuilt/$(ANDROID_HOST_TAG)/sysroot/usr/lib/aarch64-linux-android/libc++_shared.so
ANDROID_BRIDGE_JAVA  = $(ENGINE_ROOT)/platform/android/GirigaraActivity.java
ANDROID_DIST        ?= sideload
ifeq ($(ANDROID_DIST),play)
    ANDROID_MANIFEST = android/AndroidManifest.play.xml
else
    ANDROID_MANIFEST = android/AndroidManifest.xml
endif

ANDROID_CXXFLAGS = -O2 -std=c++23 -MMD -MP -fPIC -DGOMOKU_BUILD_SHARED -DGIRIGARA_USE_SHARED \
                   -I./include -I$(ENGINE_ROOT)/include \
                   -I"$(ANDROID_SYSROOT)/include" -I"$(ANDROID_SYSROOT)/include/freetype2"
ANDROID_LDFLAGS  = -shared -Wl,--no-undefined -L$(ENGINE_ANDROID_DIR) -lfanchfe -landroid -llog -lvulkan -lc++_shared

ANDROID_GAME_SRC = $(GAME_LIB_SRC) src/GomokuAndroidMain.cpp
ANDROID_LIB_OBJS = $(patsubst src/%.cpp, $(ANDROID_OBJ_DIR)/%.o, $(ANDROID_GAME_SRC))

DEPS = $(LINUX_LIB_OBJS:.o=.d) $(LINUX_BIN_OBJS:.o=.d) $(ANDROID_LIB_OBJS:.o=.d) $(WIN_CROSS_LIB_OBJS:.o=.d) $(WIN_CROSS_BIN_OBJS:.o=.d) $(WIN_NAT_LIB_OBJS:.o=.d) $(WIN_NAT_BIN_OBJS:.o=.d)

# ==========================================
# [3] Windows 64-bit 交叉編譯設定 (build/win64_cross/, -mwindows 無小黑框)
# ==========================================
WIN_CROSS_CXX        = x86_64-w64-mingw32-g++
WIN_CROSS_PREFIX     = /usr/x86_64-w64-mingw32/sys-root/mingw
WIN_CROSS_OUT_DIR    = build/win64_cross
WIN_CROSS_OBJ_DIR    = $(WIN_CROSS_OUT_DIR)/obj
WIN_CROSS_LIB_TARGET = $(WIN_CROSS_OUT_DIR)/game1.dll
WIN_CROSS_LIB_IMPLIB = $(WIN_CROSS_OUT_DIR)/libgame1.dll.a
WIN_CROSS_BIN_TARGET = $(WIN_CROSS_OUT_DIR)/gomoku.exe
ENGINE_WIN_DIR       = $(ENGINE_ROOT)/build/win64_cross
ENGINE_WIN_DLL       = $(ENGINE_WIN_DIR)/fanchfe.dll
ENGINE_WIN_IMPLIB    = $(ENGINE_WIN_DIR)/libfanchfe.dll.a

WIN_CROSS_BASE_CXXFLAGS = -O2 -std=c++23 -MMD -MP -DGIRIGARA_USE_SHARED \
                          -I./include -I$(ENGINE_ROOT)/include -I$(WIN_CROSS_PREFIX)/include/freetype2
WIN_CROSS_LIB_OBJS = $(patsubst src/%.cpp, $(WIN_CROSS_OBJ_DIR)/%.o, $(GAME_LIB_SRC))
WIN_CROSS_BIN_OBJS = $(patsubst src/%.cpp, $(WIN_CROSS_OBJ_DIR)/bin_%.o, $(LAUNCHER_SRC))

WIN_CROSS_LIB_LDFLAGS = -shared -Wl,--out-implib,$(WIN_CROSS_LIB_IMPLIB) \
                        -L$(ENGINE_WIN_DIR) -lfanchfe \
                        -L$(WIN_CROSS_PREFIX)/lib -static-libgcc -static-libstdc++ \
                        -Wl,-Bstatic -lpthread -Wl,-Bdynamic
WIN_CROSS_BIN_LDFLAGS = -mwindows -Wl,--subsystem,windows \
                        -L$(WIN_CROSS_OUT_DIR) -L$(ENGINE_WIN_DIR) -lgame1 -lfanchfe \
                        -L$(WIN_CROSS_PREFIX)/lib -static-libgcc -static-libstdc++ \
                        -Wl,-Bstatic -lstdc++ -lpthread -Wl,-Bdynamic

# ==========================================
# [4] Windows 64-bit 原生編譯設定 (MinGW-w64, build/win64_native/)
# ==========================================
WIN_NAT_SYSROOT    ?= $(if $(CXX_PATH),$(subst \,/,$(CXX_PATH))/x86-64,)
WIN_NAT_CXX         = g++
WIN_NAT_OUT_DIR     = build/win64_native
WIN_NAT_OBJ_DIR     = $(WIN_NAT_OUT_DIR)/obj
WIN_NAT_LIB_TARGET  = $(WIN_NAT_OUT_DIR)/game1.dll
WIN_NAT_LIB_IMPLIB  = $(WIN_NAT_OUT_DIR)/libgame1.dll.a
WIN_NAT_BIN_TARGET  = $(WIN_NAT_OUT_DIR)/gomoku.exe
ENGINE_WIN_NAT_DIR  = $(ENGINE_ROOT)/build/win64_native
ENGINE_WIN_NAT_DLL  = $(ENGINE_WIN_NAT_DIR)/fanchfe.dll

WIN_NAT_BASE_CXXFLAGS = -O2 -std=c++23 -MMD -MP -DGIRIGARA_USE_SHARED \
                        -I./include -I$(ENGINE_ROOT)/include \
                        -I"$(VULKAN_SDK)/Include" -I"$(VULKAN_SDK)/Include/vma" \
                        $(if $(WIN_NAT_SYSROOT),-I"$(WIN_NAT_SYSROOT)/include" -I"$(WIN_NAT_SYSROOT)/include/freetype2")
WIN_NAT_LIB_OBJS = $(patsubst src/%.cpp, $(WIN_NAT_OBJ_DIR)/%.o, $(GAME_LIB_SRC))
WIN_NAT_BIN_OBJS = $(patsubst src/%.cpp, $(WIN_NAT_OBJ_DIR)/bin_%.o, $(LAUNCHER_SRC))

WIN_NAT_LIB_LDFLAGS = -shared -Wl,--out-implib,$(WIN_NAT_LIB_IMPLIB) \
                      -L$(ENGINE_WIN_NAT_DIR) -lfanchfe \
                      $(if $(WIN_NAT_SYSROOT),-L"$(WIN_NAT_SYSROOT)/lib") -lpthread
WIN_NAT_BIN_LDFLAGS = -mwindows -Wl,--subsystem,windows \
                      -L$(WIN_NAT_OUT_DIR) -L$(ENGINE_WIN_NAT_DIR) -lgame1 -lfanchfe -lpthread

.DEFAULT_GOAL := all

# ==========================================
# 編譯計數器：每次編譯對 count.txt 內的數字 +1，並同步至 assets/count.txt 供 PC/Android 讀取
# ==========================================
bump_build_count:
ifneq ($(SKIP_BUMP_COUNT),1)
ifeq ($(OS),Windows_NT)
	@powershell -NoProfile -Command "$$p='count.txt'; $$n=0; if (Test-Path $$p) { [void][int]::TryParse((Get-Content $$p -Raw).Trim(), [ref]$$n) }; $$n++; Set-Content -Path $$p -Value $$n -NoNewline; Copy-Item -Force $$p '$(GAME_ASSETS_DIR)/count.txt'; Write-Host ('[BuildCount] count.txt -> ' + $$n)"
else
	@n=$$(cat count.txt 2>/dev/null | tr -dc '0-9'); n=$$(( $${n:-0} + 1 )); printf '%s' "$$n" > count.txt; cp -f count.txt $(GAME_ASSETS_DIR)/count.txt; echo "[BuildCount] count.txt -> $$n"
endif
endif

# ==========================================
# 全平台一次建置 (Linux: 全三平台 / Windows: Win64 原生 + Android APK)
# ==========================================
all: bump_build_count
ifeq ($(OS),Windows_NT)
	$(MAKE) SKIP_BUMP_COUNT=1 win64-native
	$(MAKE) SKIP_BUMP_COUNT=1 android-apk
	@echo "==> 已完成 Windows 原生與 Android 建置："
	@echo "    - Windows EXE : $(WIN_NAT_BIN_TARGET)"
	@echo "    - Android APK : $(ANDROID_APK_SIGNED)"
else
	$(MAKE) SKIP_BUMP_COUNT=1 linux
	$(MAKE) SKIP_BUMP_COUNT=1 win64
	$(MAKE) SKIP_BUMP_COUNT=1 android-apk
	@echo "==> 已完成三平台建置："
	@echo "    - Linux ELF   : $(LINUX_BIN_TARGET)"
	@echo "    - Windows EXE : $(WIN_CROSS_BIN_TARGET)"
	@echo "    - Android APK : $(ANDROID_APK_SIGNED)"
endif

# ==========================================
# Linux 建置目標
# ==========================================
linux: bump_build_count sync_engine_linux $(LINUX_LIB_TARGET) $(LINUX_BIN_TARGET) copy_runtime_linux

sync_engine_linux:
	$(MAKE) -C $(ENGINE_ROOT) linux-lib-fanchfe

$(LINUX_LIB_TARGET): sync_engine_linux $(LINUX_LIB_OBJS)
	@mkdir -p $(dir $@)
	$(CXX) $(LINUX_LIB_OBJS) -o $@ $(LINUX_LIB_LDFLAGS)

$(LINUX_BIN_TARGET): $(LINUX_LIB_TARGET) $(LINUX_BIN_OBJS)
	@mkdir -p $(dir $@)
	$(CXX) $(LINUX_BIN_OBJS) -o $@ $(LINUX_BIN_LDFLAGS)

$(LINUX_OBJ_DIR)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

copy_runtime_linux: sync_engine_linux
	@mkdir -p $(LINUX_OUT_DIR)/assets/shaders
	@cp --remove-destination $(ENGINE_LINUX_LIB) $(LINUX_OUT_DIR)/
	@cp --remove-destination $(ENGINE_ROOT)/assets/shaders/*.spv $(LINUX_OUT_DIR)/assets/shaders/
	@if [ -d "$(GAME_ASSETS_DIR)" ]; then cp -r --remove-destination $(GAME_ASSETS_DIR)/. $(LINUX_OUT_DIR)/assets/; fi

# ==========================================
# Android 建置目標 (API 33~36, arm64-v8a)
# ==========================================
android: bump_build_count check_android_env sync_engine_android $(ANDROID_LIB_TARGET)

.PHONY: sync_engine_android
sync_engine_android:
	$(MAKE) -C $(ENGINE_ROOT) android-lib-fanchfe

check_android_env:
ifeq ($(OS),Windows_NT)
	@if not exist $(ANDROID_CXX) ( echo [ERROR] 請先設定 ANDROID_NDK_HOME（需支援 Android 13 / API $(ANDROID_API_MIN) 以上之 NDK 工具鏈） & exit /b 1 )
else
	@if [ -z "$(ANDROID_NDK_HOME)" ] || [ ! -x "$(ANDROID_CXX)" ]; then \
		echo "[ERROR] 請先設定 ANDROID_NDK_HOME（需支援 Android 13 / API $(ANDROID_API_MIN) 以上之 NDK 工具鏈）"; \
		exit 1; \
	fi
endif

$(MICHELLE_BIN):
	$(MAKE) -C $(ENGINE_ROOT)/tool-chine/Girigara-Inmon-Shadow-Michelle BUILD_DIR="$(abspath $(ENGINE_ROOT))/build/tool-chine/Girigara-Inmon-Shadow-Michelle" $(MICHELLE_TARGET)

$(ANDROID_LIB_TARGET): sync_engine_android $(ANDROID_LIB_OBJS)
	$(call ANDROID_MKDIR,$(dir $@))
	$(ANDROID_CXX) $(ANDROID_LIB_OBJS) -o $@ $(ANDROID_LDFLAGS)

$(ANDROID_OBJ_DIR)/%.o: src/%.cpp
	$(call ANDROID_MKDIR,$(dir $@))
	$(ANDROID_CXX) $(ANDROID_CXXFLAGS) -c $< -o $@

# 使用 Michelle 產生確定性 Debug 金鑰並進行 16KiB 對齊與 APK Signature Scheme v3 簽章
$(ANDROID_KEYSTORE): $(MICHELLE_BIN)
	$(call ANDROID_MKDIR,$(dir $@))
	$(MICHELLE_CMD) gen-debug $@ $(ANDROID_KEY_PASS) $(ANDROID_KEY_SEED) "Gomoku Debug"

android-apk: android $(MICHELLE_BIN) $(ANDROID_KEYSTORE)
ifeq ($(OS),Windows_NT)
	@if exist "$(subst /,\,$(ANDROID_APK_STAGE))" rmdir /S /Q "$(subst /,\,$(ANDROID_APK_STAGE))"
	@if exist "$(subst /,\,$(ANDROID_JAVA_CLASSES))" rmdir /S /Q "$(subst /,\,$(ANDROID_JAVA_CLASSES))"
	@if exist "$(subst /,\,$(ANDROID_ASSETS_STAGE))" rmdir /S /Q "$(subst /,\,$(ANDROID_ASSETS_STAGE))"
	@if exist "$(subst /,\,$(ANDROID_APK_UNSIGNED))" del /Q "$(subst /,\,$(ANDROID_APK_UNSIGNED))"
	@if exist "$(subst /,\,$(ANDROID_APK_ALIGNED))" del /Q "$(subst /,\,$(ANDROID_APK_ALIGNED))"
	@if exist "$(subst /,\,$(ANDROID_APK_SIGNED))" del /Q "$(subst /,\,$(ANDROID_APK_SIGNED))"
	@mkdir "$(subst /,\,$(ANDROID_APK_STAGE)/lib/$(ANDROID_ABI))"
	@mkdir "$(subst /,\,$(ANDROID_ASSETS_STAGE)/shaders)"
	@mkdir "$(subst /,\,$(ANDROID_JAVA_CLASSES))"
	@copy /Y "$(subst /,\,$(ANDROID_LIB_TARGET))" "$(subst /,\,$(ANDROID_APK_STAGE)/lib/$(ANDROID_ABI))\" >nul
	@copy /Y "$(subst /,\,$(ENGINE_ANDROID_DIR)/libfanchfe.so)" "$(subst /,\,$(ANDROID_APK_STAGE)/lib/$(ANDROID_ABI))\" >nul
	@copy /Y "$(subst /,\,$(ANDROID_LIBCPP_SO))" "$(subst /,\,$(ANDROID_APK_STAGE)/lib/$(ANDROID_ABI))\" >nul
	@copy /Y "$(subst /,\,$(ENGINE_ROOT)/assets/shaders)\*.spv" "$(subst /,\,$(ANDROID_ASSETS_STAGE)/shaders)\" >nul
	@if exist "$(subst /,\,$(GAME_ASSETS_DIR))" xcopy /E /I /Q /Y "$(subst /,\,$(GAME_ASSETS_DIR))" "$(subst /,\,$(ANDROID_ASSETS_STAGE))" >nul
else
	@rm -rf $(ANDROID_APK_STAGE) $(ANDROID_JAVA_CLASSES) $(ANDROID_ASSETS_STAGE) $(ANDROID_APK_UNSIGNED) $(ANDROID_APK_ALIGNED) $(ANDROID_APK_SIGNED)
	@mkdir -p $(ANDROID_APK_STAGE)/lib/$(ANDROID_ABI) \
	          $(ANDROID_ASSETS_STAGE)/shaders \
	          $(ANDROID_JAVA_CLASSES)
	@cp -f $(ANDROID_LIB_TARGET) $(ANDROID_APK_STAGE)/lib/$(ANDROID_ABI)/
	@cp -f $(ENGINE_ANDROID_DIR)/libfanchfe.so $(ANDROID_APK_STAGE)/lib/$(ANDROID_ABI)/
	@cp -f $(ANDROID_LIBCPP_SO) $(ANDROID_APK_STAGE)/lib/$(ANDROID_ABI)/
	@cp -f $(ENGINE_ROOT)/assets/shaders/*.spv $(ANDROID_ASSETS_STAGE)/shaders/
	@if [ -d "$(GAME_ASSETS_DIR)" ]; then cp -r -f $(GAME_ASSETS_DIR)/. $(ANDROID_ASSETS_STAGE)/; fi
endif
	javac --release 11 -cp "$(ANDROID_PLATFORM)" -d $(ANDROID_JAVA_CLASSES) \
		$(ANDROID_BRIDGE_JAVA)
	$(ANDROID_D8) --min-api $(ANDROID_API_MIN) --lib "$(ANDROID_PLATFORM)" \
		--output $(ANDROID_APK_STAGE) \
		$(ANDROID_JAVA_CLASSES)/com/hahenru/girigara/*.class
	$(ANDROID_AAPT2) link \
		-o $(ANDROID_APK_UNSIGNED) \
		-I "$(ANDROID_PLATFORM)" \
		--manifest $(ANDROID_MANIFEST) \
		-A $(ANDROID_ASSETS_STAGE)
	$(MICHELLE_CMD) pack $(ANDROID_APK_UNSIGNED) $(ANDROID_APK_STAGE) $(ANDROID_APK_ALIGNED)
	$(MICHELLE_CMD) sign-debug $(ANDROID_KEYSTORE) $(ANDROID_KEY_PASS) \
		$(ANDROID_APK_ALIGNED) $(ANDROID_APK_SIGNED) $(ANDROID_LINEAGE)
	@echo "==> 已完成測試簽名 APK (v3)：$(ANDROID_APK_SIGNED)"

# ==========================================
# Windows 64-bit 交叉編譯目標 (-mwindows 純圖形視窗無小黑框)
# ==========================================
win64: bump_build_count sync_engine_win64 $(WIN_CROSS_LIB_TARGET) $(WIN_CROSS_BIN_TARGET) copy_runtime_win64
	@echo "==> 已完成 Windows 64-bit 圖形版（-mwindows 無小黑框）：$(WIN_CROSS_BIN_TARGET)"

sync_engine_win64:
	$(MAKE) -C $(ENGINE_ROOT) win64-lib-fanchfe

$(WIN_CROSS_LIB_TARGET): sync_engine_win64 $(WIN_CROSS_LIB_OBJS)
	@mkdir -p $(dir $@)
	$(WIN_CROSS_CXX) $(WIN_CROSS_LIB_OBJS) -o $@ $(WIN_CROSS_LIB_LDFLAGS)

$(WIN_CROSS_BIN_TARGET): $(WIN_CROSS_LIB_TARGET) $(WIN_CROSS_BIN_OBJS)
	@mkdir -p $(dir $@)
	$(WIN_CROSS_CXX) $(WIN_CROSS_BIN_OBJS) -o $@ $(WIN_CROSS_BIN_LDFLAGS)

$(WIN_CROSS_OBJ_DIR)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(WIN_CROSS_CXX) $(WIN_CROSS_BASE_CXXFLAGS) -DGOMOKU_BUILD_SHARED -c $< -o $@

$(WIN_CROSS_OBJ_DIR)/bin_%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(WIN_CROSS_CXX) $(WIN_CROSS_BASE_CXXFLAGS) -c $< -o $@

copy_runtime_win64: sync_engine_win64
	@mkdir -p $(WIN_CROSS_OUT_DIR)/assets/shaders
	@cp --remove-destination $(ENGINE_WIN_DLL) $(WIN_CROSS_OUT_DIR)/
	@cp --remove-destination $(ENGINE_ROOT)/assets/shaders/*.spv $(WIN_CROSS_OUT_DIR)/assets/shaders/
	@if [ -d "$(GAME_ASSETS_DIR)" ]; then cp -r --remove-destination $(GAME_ASSETS_DIR)/. $(WIN_CROSS_OUT_DIR)/assets/; fi

# ==========================================
# Windows 64-bit 原生編譯目標 (MinGW-w64, -mwindows 無小黑框)
# ==========================================
win64-native: bump_build_count sync_engine_win64_native $(WIN_NAT_LIB_TARGET) $(WIN_NAT_BIN_TARGET) copy_runtime_win64_native
	@echo "==> 已完成 Windows 64-bit 原生圖形版：$(WIN_NAT_BIN_TARGET)"

sync_engine_win64_native:
	$(MAKE) -C $(ENGINE_ROOT) win64-native-lib-fanchfe

$(WIN_NAT_LIB_TARGET): sync_engine_win64_native $(WIN_NAT_LIB_OBJS)
	$(call ANDROID_MKDIR,$(dir $@))
	$(WIN_NAT_CXX) $(WIN_NAT_LIB_OBJS) -o $@ $(WIN_NAT_LIB_LDFLAGS)

$(WIN_NAT_BIN_TARGET): $(WIN_NAT_LIB_TARGET) $(WIN_NAT_BIN_OBJS)
	$(call ANDROID_MKDIR,$(dir $@))
	$(WIN_NAT_CXX) $(WIN_NAT_BIN_OBJS) -o $@ $(WIN_NAT_BIN_LDFLAGS)

$(WIN_NAT_OBJ_DIR)/%.o: src/%.cpp
	$(call ANDROID_MKDIR,$(dir $@))
	$(WIN_NAT_CXX) $(WIN_NAT_BASE_CXXFLAGS) -DGOMOKU_BUILD_SHARED -c $< -o $@

$(WIN_NAT_OBJ_DIR)/bin_%.o: src/%.cpp
	$(call ANDROID_MKDIR,$(dir $@))
	$(WIN_NAT_CXX) $(WIN_NAT_BASE_CXXFLAGS) -c $< -o $@

copy_runtime_win64_native: sync_engine_win64_native
ifeq ($(OS),Windows_NT)
	@if not exist "$(subst /,\,$(WIN_NAT_OUT_DIR)/assets/shaders)" mkdir "$(subst /,\,$(WIN_NAT_OUT_DIR)/assets/shaders)"
	@copy /Y "$(subst /,\,$(ENGINE_WIN_NAT_DLL))" "$(subst /,\,$(WIN_NAT_OUT_DIR))\" >nul
	@for /f "delims=" %%i in ('where $(WIN_NAT_CXX)') do @( \
		if exist "%%~dpilibgcc_s_seh-1.dll" copy /Y "%%~dpilibgcc_s_seh-1.dll" "$(subst /,\,$(WIN_NAT_OUT_DIR))\" >nul & \
		if exist "%%~dpilibstdc++-6.dll" copy /Y "%%~dpilibstdc++-6.dll" "$(subst /,\,$(WIN_NAT_OUT_DIR))\" >nul & \
		if exist "%%~dpilibwinpthread-1.dll" copy /Y "%%~dpilibwinpthread-1.dll" "$(subst /,\,$(WIN_NAT_OUT_DIR))\" >nul \
	)
	@copy /Y "$(subst /,\,$(ENGINE_ROOT)/assets/shaders)\*.spv" "$(subst /,\,$(WIN_NAT_OUT_DIR)/assets/shaders)\" >nul
	@if exist "$(subst /,\,$(GAME_ASSETS_DIR))" xcopy /E /I /Q /Y "$(subst /,\,$(GAME_ASSETS_DIR))" "$(subst /,\,$(WIN_NAT_OUT_DIR)/assets)" >nul
else
	@mkdir -p $(WIN_NAT_OUT_DIR)/assets/shaders
	@cp --remove-destination $(ENGINE_WIN_NAT_DLL) $(WIN_NAT_OUT_DIR)/
	@cp --remove-destination $(ENGINE_ROOT)/assets/shaders/*.spv $(WIN_NAT_OUT_DIR)/assets/shaders/
	@if [ -d "$(GAME_ASSETS_DIR)" ]; then cp -r --remove-destination $(GAME_ASSETS_DIR)/. $(WIN_NAT_OUT_DIR)/assets/; fi
endif

# ==========================================
# 清理與輔助
# ==========================================
clean:
ifeq ($(OS),Windows_NT)
	@if exist build rmdir /S /Q build
else
	rm -rf build
endif

-include $(DEPS)

.PHONY: all bump_build_count linux win64 win64-native android android-apk sync_engine_linux sync_engine_win64 sync_engine_win64_native sync_engine_android check_android_env copy_runtime_linux copy_runtime_win64 copy_runtime_win64_native clean
