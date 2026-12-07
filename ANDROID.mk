# ==========================================
# [4] Android NDK 動態庫交叉編譯設定 (minSdk 33 / targetSdk 36, arm64-v8a)
#     輸出至 build/AndroidSo/arm64-v8a/（供一般 APK 直接動態連結並內嵌，不含 Provider 遍歷符號）
# ==========================================
ifeq ($(HOST_OS),Windows)
    ANDROID_HOME_NORM := $(subst \,/,$(ANDROID_HOME))
    ANDROID_NDK_NORM  := $(subst \,/,$(ANDROID_NDK_HOME))
    ANDROID_HOME      := $(if $(wildcard $(ANDROID_HOME_NORM)/ndk/*),$(ANDROID_HOME_NORM),$(subst \,/,$(LOCALAPPDATA))/Android/Sdk)
    ANDROID_NDK_HOME  := $(if $(wildcard $(ANDROID_NDK_NORM)/toolchains),$(ANDROID_NDK_NORM),$(firstword $(wildcard $(ANDROID_HOME)/ndk/*)))
    ANDROID_SYSROOT   ?= $(if $(CXX_PATH),$(subst \,/,$(CXX_PATH))/arm-v8a,$(subst \,/,$(USERPROFILE))/Android/sysroot-arm64)
    ANDROID_HOST_TAG   = windows-x86_64
    ANDROID_ABI        = arm64-v8a
    ANDROID_API_MIN    = 33
    ANDROID_OUT_DIR    = $(ROOT_BUILD_DIR)/AndroidSo/$(ANDROID_ABI)
    ANDROID_CXX        = "$(subst /,\,$(ANDROID_NDK_HOME)/toolchains/llvm/prebuilt/$(ANDROID_HOST_TAG)/bin/aarch64-linux-android$(ANDROID_API_MIN)-clang++.cmd)"
    ANDROID_MKDIR      = @if not exist "$(subst /,\,$(1))" mkdir "$(subst /,\,$(1))"
else
    ANDROID_HOME      := $(if $(wildcard $(ANDROID_HOME)/ndk/*),$(ANDROID_HOME),$(HOME)/Android/Sdk)
    ANDROID_NDK_HOME  := $(if $(wildcard $(ANDROID_NDK_HOME)/toolchains),$(ANDROID_NDK_HOME),$(firstword $(wildcard $(ANDROID_HOME)/ndk/*)))
    ANDROID_SYSROOT   ?= $(if $(CXX_PATH),$(CXX_PATH)/arm-v8a,$(HOME)/Android/sysroot-arm64)
    ANDROID_HOST_TAG   = linux-x86_64
    ANDROID_ABI        = arm64-v8a
    ANDROID_API_MIN    = 33
    ANDROID_OUT_DIR    = $(ROOT_BUILD_DIR)/AndroidSo/$(ANDROID_ABI)
    ANDROID_CXX        = $(ANDROID_NDK_HOME)/toolchains/llvm/prebuilt/$(ANDROID_HOST_TAG)/bin/aarch64-linux-android$(ANDROID_API_MIN)-clang++
    ANDROID_MKDIR      = @mkdir -p $(1)
endif

ANDROID_CXXFLAGS = -O2 -std=c++23 -MMD -MP -fPIC -DGIRIGARA_BUILD_SHARED \
                   -I./include -I"$(ANDROID_SYSROOT)/include" -I"$(ANDROID_SYSROOT)/include/freetype2"
ANDROID_LDFLAGS        = -shared -L"$(ANDROID_SYSROOT)/lib" -lvulkan -lvk-bootstrap -lfreetype -lminiz -lenet -landroid -llog -lm -lc++_shared
ANDROID_SERVER_LDFLAGS = -shared -L"$(ANDROID_SYSROOT)/lib" -lminiz -lenet -llog -lm -lc++_shared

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
	$(call ANDROID_MKDIR,$(dir $@))
	$(ANDROID_CXX) $(ANDROID_LIB_FANCHFE_OBJS) -o $@ $(ANDROID_LDFLAGS)

$(ANDROID_OUT_DIR)/obj/LibFanchfe/%.o: src/%.cpp
	$(call ANDROID_MKDIR,$(dir $@))
	$(ANDROID_CXX) $(ANDROID_CXXFLAGS) -c $< -o $@

android-lib-akira: $(SPV_SHADERS) $(ANDROID_LIB_AKIRA)
$(ANDROID_LIB_AKIRA): $(ANDROID_LIB_AKIRA_OBJS)
	$(call ANDROID_MKDIR,$(dir $@))
	$(ANDROID_CXX) $(ANDROID_LIB_AKIRA_OBJS) -o $@ $(ANDROID_LDFLAGS)

$(ANDROID_OUT_DIR)/obj/LibAkira/%.o: src/%.cpp
	$(call ANDROID_MKDIR,$(dir $@))
	$(ANDROID_CXX) $(ANDROID_CXXFLAGS) -DGIRIGARA_PURE_CLIENT -c $< -o $@

android-lib-noryk: $(ANDROID_LIB_NORYK)
$(ANDROID_LIB_NORYK): $(ANDROID_LIB_NORYK_OBJS)
	$(call ANDROID_MKDIR,$(dir $@))
	$(ANDROID_CXX) $(ANDROID_LIB_NORYK_OBJS) -o $@ $(ANDROID_SERVER_LDFLAGS)

$(ANDROID_OUT_DIR)/obj/LibNoryk/%.o: src/%.cpp
	$(call ANDROID_MKDIR,$(dir $@))
	$(ANDROID_CXX) $(ANDROID_CXXFLAGS) -DGIRIGARA_SERVER -c $< -o $@

.PHONY: android-libs android-lib-fanchfe android-lib-akira android-lib-noryk
