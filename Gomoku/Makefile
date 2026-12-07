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
ANDROID_KEYSTORE     = build/android/debug.keystore
ANDROID_APK_UNSIGNED = build/android/com.hahenru.gomoku-unsigned.apk
ANDROID_APK_ALIGNED  = build/android/com.hahenru.gomoku-aligned.apk
ANDROID_APK_SIGNED   = build/android/com.hahenru.gomoku-debug.apk
ENGINE_ANDROID_DIR  ?= $(ENGINE_ROOT)/build/AndroidSo/$(ANDROID_ABI)
ifeq ($(OS),Windows_NT)
    ANDROID_CXX      = "$(subst /,\,$(ANDROID_NDK_HOME)/toolchains/llvm/prebuilt/$(ANDROID_HOST_TAG)/bin/aarch64-linux-android$(ANDROID_API_MIN)-clang++$(ANDROID_CXX_EXT))"
    ANDROID_CC       = "$(subst /,\,$(ANDROID_NDK_HOME)/toolchains/llvm/prebuilt/$(ANDROID_HOST_TAG)/bin/aarch64-linux-android$(ANDROID_API_MIN)-clang$(ANDROID_CXX_EXT))"
else
    ANDROID_CXX      = $(ANDROID_NDK_HOME)/toolchains/llvm/prebuilt/$(ANDROID_HOST_TAG)/bin/aarch64-linux-android$(ANDROID_API_MIN)-clang++
    ANDROID_CC       = $(ANDROID_NDK_HOME)/toolchains/llvm/prebuilt/$(ANDROID_HOST_TAG)/bin/aarch64-linux-android$(ANDROID_API_MIN)-clang
endif
ANDROID_GLUE_DIR     = $(ANDROID_NDK_HOME)/sources/android/native_app_glue
ANDROID_GLUE_OBJ     = $(ANDROID_OBJ_DIR)/android_native_app_glue.o
ANDROID_LIBCPP_SO    = $(ANDROID_NDK_HOME)/toolchains/llvm/prebuilt/$(ANDROID_HOST_TAG)/sysroot/usr/lib/aarch64-linux-android/libc++_shared.so

ANDROID_CXXFLAGS = -O2 -std=c++23 -MMD -MP -fPIC -DGOMOKU_BUILD_SHARED -DGIRIGARA_USE_SHARED \
                   -I./include -I$(ENGINE_ROOT)/include -I"$(ANDROID_GLUE_DIR)" \
                   -I"$(ANDROID_SYSROOT)/include" -I"$(ANDROID_SYSROOT)/include/freetype2"
ANDROID_LDFLAGS  = -shared -Wl,--no-undefined -u ANativeActivity_onCreate -L$(ENGINE_ANDROID_DIR) -lfanchfe -landroid -llog -lvulkan -lc++_shared

ANDROID_GAME_SRC = $(GAME_LIB_SRC) src/GomokuAndroidMain.cpp
ANDROID_LIB_OBJS = $(patsubst src/%.cpp, $(ANDROID_OBJ_DIR)/%.o, $(ANDROID_GAME_SRC)) $(ANDROID_GLUE_OBJ)

DEPS = $(LINUX_LIB_OBJS:.o=.d) $(LINUX_BIN_OBJS:.o=.d) $(ANDROID_LIB_OBJS:.o=.d) $(WIN_CROSS_LIB_OBJS:.o=.d) $(WIN_CROSS_BIN_OBJS:.o=.d)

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

.DEFAULT_GOAL := all

# ==========================================
# 全平台一次建置 (Linux ELF + Windows EXE + Android APK)
# ==========================================
all:
	$(MAKE) linux
	$(MAKE) win64
	$(MAKE) android-apk
	@echo "==> 已完成三平台建置："
	@echo "    - Linux ELF   : $(LINUX_BIN_TARGET)"
	@echo "    - Windows EXE : $(WIN_CROSS_BIN_TARGET)"
	@echo "    - Android APK : $(ANDROID_APK_SIGNED)"

# ==========================================
# Linux 建置目標
# ==========================================
linux: sync_engine_linux $(LINUX_LIB_TARGET) $(LINUX_BIN_TARGET) copy_runtime_linux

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
android: check_android_env sync_engine_android $(ANDROID_LIB_TARGET)

.PHONY: sync_engine_android
sync_engine_android:
	$(MAKE) -C $(ENGINE_ROOT) android-lib-fanchfe

check_android_env:
	@if [ -z "$(ANDROID_NDK_HOME)" ] || [ ! -x "$(ANDROID_CXX)" ]; then \
		echo "[ERROR] 請先設定 ANDROID_NDK_HOME（需支援 Android 13 / API $(ANDROID_API_MIN) 以上之 NDK 工具鏈）"; \
		exit 1; \
	fi

$(ANDROID_LIB_TARGET): sync_engine_android $(ANDROID_LIB_OBJS)
	@mkdir -p $(dir $@)
	$(ANDROID_CXX) $(ANDROID_LIB_OBJS) -o $@ $(ANDROID_LDFLAGS)

$(ANDROID_GLUE_OBJ): $(ANDROID_GLUE_DIR)/android_native_app_glue.c
	@mkdir -p $(dir $@)
	$(ANDROID_CC) -O2 -fPIC -I$(ANDROID_GLUE_DIR) -c $< -o $@

$(ANDROID_OBJ_DIR)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(ANDROID_CXX) $(ANDROID_CXXFLAGS) -c $< -o $@

# 使用 Android Debug 測試金鑰打包並簽署 APK（允許備份、允許偵錯、內附 libc++_shared.so）
$(ANDROID_KEYSTORE):
	@mkdir -p $(dir $@)
	keytool -genkeypair -v -keystore $@ -storepass android -alias androiddebugkey \
		-keypass android -keyalg RSA -keysize 2048 -validity 10000 \
		-dname "CN=Android Debug,O=Android,C=US"

android-apk: android $(ANDROID_KEYSTORE)
	@rm -rf $(ANDROID_APK_STAGE) $(ANDROID_APK_UNSIGNED) $(ANDROID_APK_ALIGNED) $(ANDROID_APK_SIGNED)
	@mkdir -p $(ANDROID_APK_STAGE)/lib/$(ANDROID_ABI) \
	          $(ANDROID_APK_STAGE)/assets/shaders \
	          $(ANDROID_APK_STAGE)/java_classes
	@cp -f $(ANDROID_LIB_TARGET) $(ANDROID_APK_STAGE)/lib/$(ANDROID_ABI)/
	@cp -f $(ENGINE_ANDROID_DIR)/libfanchfe.so $(ANDROID_APK_STAGE)/lib/$(ANDROID_ABI)/
	@cp -f $(ANDROID_LIBCPP_SO) $(ANDROID_APK_STAGE)/lib/$(ANDROID_ABI)/
	@cp -f $(ENGINE_ROOT)/assets/shaders/*.spv $(ANDROID_APK_STAGE)/assets/shaders/
	@if [ -d "$(GAME_ASSETS_DIR)" ]; then cp -r -f $(GAME_ASSETS_DIR)/. $(ANDROID_APK_STAGE)/assets/; fi
	javac --release 11 -cp $(ANDROID_PLATFORM) -d $(ANDROID_APK_STAGE)/java_classes \
		android/java/com/hahenru/gomoku/GomokuActivity.java
	$(ANDROID_BUILD_TOOLS)/d8 --min-api $(ANDROID_API_MIN) --lib $(ANDROID_PLATFORM) \
		--output $(ANDROID_APK_STAGE) \
		$(ANDROID_APK_STAGE)/java_classes/com/hahenru/gomoku/*.class
	$(ANDROID_BUILD_TOOLS)/aapt2 link \
		-o $(ANDROID_APK_UNSIGNED) \
		-I $(ANDROID_PLATFORM) \
		--manifest android/AndroidManifest.xml \
		-A $(ANDROID_APK_STAGE)/assets
	cd $(ANDROID_APK_STAGE) && zip -0 -q -r ../$(notdir $(ANDROID_APK_UNSIGNED)) lib/ && zip -q ../$(notdir $(ANDROID_APK_UNSIGNED)) classes.dex
	$(ANDROID_BUILD_TOOLS)/zipalign -f -p 4 $(ANDROID_APK_UNSIGNED) $(ANDROID_APK_ALIGNED)
	$(ANDROID_BUILD_TOOLS)/apksigner sign \
		--ks $(ANDROID_KEYSTORE) \
		--ks-pass pass:android \
		--key-pass pass:android \
		--out $(ANDROID_APK_SIGNED) \
		$(ANDROID_APK_ALIGNED)
	@echo "==> 已完成測試簽名 APK：$(ANDROID_APK_SIGNED)"

# ==========================================
# Windows 64-bit 交叉編譯目標 (-mwindows 純圖形視窗無小黑框)
# ==========================================
win64: sync_engine_win64 $(WIN_CROSS_LIB_TARGET) $(WIN_CROSS_BIN_TARGET) copy_runtime_win64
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
# 清理與輔助
# ==========================================
clean:
	rm -rf build

-include $(DEPS)

.PHONY: all linux win64 android android-apk sync_engine_linux sync_engine_win64 sync_engine_android check_android_env copy_runtime_linux copy_runtime_win64 clean
