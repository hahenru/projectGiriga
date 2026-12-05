# ==========================================
# [4] Android NDK 動態庫交叉編譯設定 (minSdk 33 / targetSdk 36, arm64-v8a)
#     輸出至 build/AndroidSo/arm64-v8a/（供一般 APK 直接動態連結並內嵌，不含 Provider 遍歷符號）
# ==========================================
ANDROID_HOME       := $(if $(wildcard $(ANDROID_HOME)/ndk/*),$(ANDROID_HOME),$(HOME)/Android/Sdk)
ANDROID_NDK_HOME   := $(if $(wildcard $(ANDROID_NDK_HOME)/toolchains),$(ANDROID_NDK_HOME),$(firstword $(wildcard $(ANDROID_HOME)/ndk/*)))
ANDROID_SYSROOT    ?= $(HOME)/Android/sysroot-arm64
ANDROID_ABI         = arm64-v8a
ANDROID_API_MIN     = 33
ANDROID_OUT_DIR     = $(ROOT_BUILD_DIR)/AndroidSo/$(ANDROID_ABI)
ANDROID_CXX         = $(ANDROID_NDK_HOME)/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android$(ANDROID_API_MIN)-clang++

ANDROID_CXXFLAGS = -O2 -std=c++23 -MMD -MP -fPIC -DGIRIGARA_BUILD_SHARED \
                   -I./include -I$(ANDROID_SYSROOT)/include -I$(ANDROID_SYSROOT)/include/freetype2
ANDROID_LDFLAGS        = -shared -L$(ANDROID_SYSROOT)/lib -lvulkan -lvk-bootstrap -lfreetype -lminiz -lenet -landroid -llog -lm -lc++_shared
ANDROID_SERVER_LDFLAGS = -shared -L$(ANDROID_SYSROOT)/lib -lminiz -lenet -llog -lm -lc++_shared

ANDROID_LIB_FANCHFE_SRC = $(filter-out src/Window/WindowManager.cpp, $(LIB_FANCHFE_SRC))
ANDROID_LIB_AKIRA_SRC   = $(filter-out src/Window/WindowManager.cpp, $(LIB_AKIRA_SRC))
ANDROID_LIB_NORYK_SRC   = $(LIB_NORYK_SRC)

ANDROID_LIB_FANCHFE_OBJS = $(patsubst src/%.cpp, $(ANDROID_OUT_DIR)/obj/LibFanchfe/%.o, $(filter %.cpp, $(ANDROID_LIB_FANCHFE_SRC)))
ANDROID_LIB_AKIRA_OBJS   = $(patsubst src/%.cpp, $(ANDROID_OUT_DIR)/obj/LibAkira/%.o,   $(filter %.cpp, $(ANDROID_LIB_AKIRA_SRC)))
ANDROID_LIB_NORYK_OBJS   = $(patsubst src/%.cpp, $(ANDROID_OUT_DIR)/obj/LibNoryk/%.o,   $(filter %.cpp, $(ANDROID_LIB_NORYK_SRC)))

ANDROID_LIB_FANCHFE = $(ANDROID_OUT_DIR)/libfanchfe.so
ANDROID_LIB_AKIRA   = $(ANDROID_OUT_DIR)/libakira.so
ANDROID_LIB_NORYK   = $(ANDROID_OUT_DIR)/libnoryk.so

DEPS += $(ANDROID_LIB_FANCHFE_OBJS:.o=.d) $(ANDROID_LIB_AKIRA_OBJS:.o=.d) $(ANDROID_LIB_NORYK_OBJS:.o=.d)

android-libs: android-lib-fanchfe android-lib-akira android-lib-noryk

android-lib-fanchfe: $(SPV_SHADERS) $(ANDROID_LIB_FANCHFE)
$(ANDROID_LIB_FANCHFE): $(ANDROID_LIB_FANCHFE_OBJS)
	@mkdir -p $(dir $@)
	$(ANDROID_CXX) $(ANDROID_LIB_FANCHFE_OBJS) -o $@ $(ANDROID_LDFLAGS)

$(ANDROID_OUT_DIR)/obj/LibFanchfe/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(ANDROID_CXX) $(ANDROID_CXXFLAGS) -c $< -o $@

android-lib-akira: $(SPV_SHADERS) $(ANDROID_LIB_AKIRA)
$(ANDROID_LIB_AKIRA): $(ANDROID_LIB_AKIRA_OBJS)
	@mkdir -p $(dir $@)
	$(ANDROID_CXX) $(ANDROID_LIB_AKIRA_OBJS) -o $@ $(ANDROID_LDFLAGS)

$(ANDROID_OUT_DIR)/obj/LibAkira/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(ANDROID_CXX) $(ANDROID_CXXFLAGS) -DGIRIGARA_PURE_CLIENT -c $< -o $@

android-lib-noryk: $(ANDROID_LIB_NORYK)
$(ANDROID_LIB_NORYK): $(ANDROID_LIB_NORYK_OBJS)
	@mkdir -p $(dir $@)
	$(ANDROID_CXX) $(ANDROID_LIB_NORYK_OBJS) -o $@ $(ANDROID_SERVER_LDFLAGS)

$(ANDROID_OUT_DIR)/obj/LibNoryk/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(ANDROID_CXX) $(ANDROID_CXXFLAGS) -DGIRIGARA_SERVER -c $< -o $@

.PHONY: android-libs android-lib-fanchfe android-lib-akira android-lib-noryk
