# ==========================================
# Gomoku (com.hahenru.gomoku) - 獨立遊戲 Makefile
# 僅支援 Linux 與 Android，使用混合端引擎 libfanchfe.so
# 遊戲本體編譯為 libgame1.so（純 C++23 匯出，無 C ABI）
# ==========================================
PACKAGE_NAME = com.hahenru.gomoku
ENGINE_ROOT  = ..

GAME_LIB_SRC = \
	src/GomokuRules.cpp \
	src/GomokuBoardView.cpp \
	src/GomokuMenuScene.cpp \
	src/GomokuBoardScene.cpp \
	src/GomokuSettingsScene.cpp \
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
ANDROID_HOME        := $(if $(wildcard $(ANDROID_HOME)/ndk/*),$(ANDROID_HOME),$(HOME)/Android/Sdk)
ANDROID_NDK_HOME    := $(if $(wildcard $(ANDROID_NDK_HOME)/toolchains),$(ANDROID_NDK_HOME),$(firstword $(wildcard $(ANDROID_HOME)/ndk/*)))
ANDROID_BUILD_TOOLS := $(if $(wildcard $(ANDROID_BUILD_TOOLS)/aapt2),$(ANDROID_BUILD_TOOLS),$(firstword $(wildcard $(ANDROID_HOME)/build-tools/*)))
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
ENGINE_ANDROID_DIR  ?= $(ENGINE_ROOT)/build/android/$(ANDROID_ABI)
ANDROID_CXX          = $(ANDROID_NDK_HOME)/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android$(ANDROID_API_MIN)-clang++
ANDROID_CC           = $(ANDROID_NDK_HOME)/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android$(ANDROID_API_MIN)-clang
ANDROID_GLUE_DIR     = $(ANDROID_NDK_HOME)/sources/android/native_app_glue
ANDROID_GLUE_OBJ     = $(ANDROID_OBJ_DIR)/android_native_app_glue.o
ANDROID_LIBCPP_SO    = $(ANDROID_NDK_HOME)/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/lib/aarch64-linux-android/libc++_shared.so

ANDROID_SYSROOT     ?= $(HOME)/Android/sysroot-arm64
ANDROID_CXXFLAGS = -O2 -std=c++23 -MMD -MP -fPIC -DGOMOKU_BUILD_SHARED -DGIRIGARA_USE_SHARED \
                   -I./include -I$(ENGINE_ROOT)/include -I$(ANDROID_GLUE_DIR) \
                   -I$(ANDROID_SYSROOT)/include -I$(ANDROID_SYSROOT)/include/freetype2
ANDROID_LDFLAGS  = -shared -u ANativeActivity_onCreate -L$(ENGINE_ANDROID_DIR) -lfanchfe -landroid -llog -lvulkan -lc++_shared

ANDROID_GAME_SRC = $(GAME_LIB_SRC) src/GomokuAndroidMain.cpp
ANDROID_LIB_OBJS = $(patsubst src/%.cpp, $(ANDROID_OBJ_DIR)/%.o, $(ANDROID_GAME_SRC)) $(ANDROID_GLUE_OBJ)

DEPS = $(LINUX_LIB_OBJS:.o=.d) $(LINUX_BIN_OBJS:.o=.d) $(ANDROID_LIB_OBJS:.o=.d)

.DEFAULT_GOAL := linux

# ==========================================
# Linux 建置目標
# ==========================================
linux: $(LINUX_LIB_TARGET) $(LINUX_BIN_TARGET) copy_runtime_linux

$(ENGINE_LINUX_LIB):
	$(MAKE) -C $(ENGINE_ROOT) linux-lib-fanchfe

$(LINUX_LIB_TARGET): $(ENGINE_LINUX_LIB) $(LINUX_LIB_OBJS)
	@mkdir -p $(dir $@)
	$(CXX) $(LINUX_LIB_OBJS) -o $@ $(LINUX_LIB_LDFLAGS)

$(LINUX_BIN_TARGET): $(LINUX_LIB_TARGET) $(LINUX_BIN_OBJS)
	@mkdir -p $(dir $@)
	$(CXX) $(LINUX_BIN_OBJS) -o $@ $(LINUX_BIN_LDFLAGS)

$(LINUX_OBJ_DIR)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

copy_runtime_linux: $(ENGINE_LINUX_LIB)
	@mkdir -p $(LINUX_OUT_DIR)/assets/shaders $(LINUX_OUT_DIR)/assets/font
	@cp --remove-destination $(ENGINE_LINUX_LIB) $(LINUX_OUT_DIR)/
	@cp --remove-destination $(ENGINE_ROOT)/assets/shaders/*.spv $(LINUX_OUT_DIR)/assets/shaders/
	@cp --remove-destination $(ENGINE_ROOT)/assets/font/NaikaiFont-Regular.ttf $(LINUX_OUT_DIR)/assets/font/

# ==========================================
# Android 建置目標 (API 33~36, arm64-v8a)
# ==========================================
android: check_android_env $(ANDROID_LIB_TARGET)

check_android_env:
	@if [ -z "$(ANDROID_NDK_HOME)" ] || [ ! -x "$(ANDROID_CXX)" ]; then \
		echo "[ERROR] 請先設定 ANDROID_NDK_HOME（需支援 Android 13 / API $(ANDROID_API_MIN) 以上之 NDK 工具鏈）"; \
		exit 1; \
	fi
	@if [ ! -f "$(ENGINE_ANDROID_DIR)/libfanchfe.so" ]; then \
		echo "[ERROR] 找不到 Android 版混合端引擎庫：$(ENGINE_ANDROID_DIR)/libfanchfe.so"; \
		exit 1; \
	fi

$(ANDROID_LIB_TARGET): $(ANDROID_LIB_OBJS)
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
	          $(ANDROID_APK_STAGE)/assets/font
	@cp -f $(ANDROID_LIB_TARGET) $(ANDROID_APK_STAGE)/lib/$(ANDROID_ABI)/
	@cp -f $(ENGINE_ANDROID_DIR)/libfanchfe.so $(ANDROID_APK_STAGE)/lib/$(ANDROID_ABI)/
	@cp -f $(ANDROID_LIBCPP_SO) $(ANDROID_APK_STAGE)/lib/$(ANDROID_ABI)/
	@cp -f $(ENGINE_ROOT)/assets/shaders/*.spv $(ANDROID_APK_STAGE)/assets/shaders/
	@cp -f $(ENGINE_ROOT)/assets/font/NaikaiFont-Regular.ttf $(ANDROID_APK_STAGE)/assets/font/
	$(ANDROID_BUILD_TOOLS)/aapt2 link \
		-o $(ANDROID_APK_UNSIGNED) \
		-I $(ANDROID_PLATFORM) \
		--manifest android/AndroidManifest.xml \
		-A $(ANDROID_APK_STAGE)/assets
	cd $(ANDROID_APK_STAGE) && zip -0 -q -r ../$(notdir $(ANDROID_APK_UNSIGNED)) lib/
	$(ANDROID_BUILD_TOOLS)/zipalign -f -p 4 $(ANDROID_APK_UNSIGNED) $(ANDROID_APK_ALIGNED)
	$(ANDROID_BUILD_TOOLS)/apksigner sign \
		--ks $(ANDROID_KEYSTORE) \
		--ks-pass pass:android \
		--key-pass pass:android \
		--out $(ANDROID_APK_SIGNED) \
		$(ANDROID_APK_ALIGNED)
	@echo "==> 已完成測試簽名 APK：$(ANDROID_APK_SIGNED)"

# ==========================================
# 清理與輔助
# ==========================================
clean:
	rm -rf build

-include $(DEPS)

.PHONY: linux android android-apk check_android_env copy_runtime_linux clean
