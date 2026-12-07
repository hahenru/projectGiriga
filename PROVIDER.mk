# ==========================================
# [5] Android 純動態庫提供者 APK (com.hahenru.enging.girigara.v1.official.provider)
#     所有提供者原始碼位於 Provider/，僅此版本匯出 GirigaraProvider::enumerateLibraries
#     打包 / 對齊 / 確定性金鑰 / APK Signature Scheme v3 簽章一律由 Michelle 執行
# ==========================================
PROVIDER_DIR             = Provider
ANDROID_BUILD_TOOLS     := $(if $(wildcard $(subst \,/,$(ANDROID_BUILD_TOOLS))/aapt2*),$(subst \,/,$(ANDROID_BUILD_TOOLS)),$(firstword $(wildcard $(ANDROID_HOME)/build-tools/*)))
ANDROID_PLATFORM        ?= $(ANDROID_HOME)/platforms/android-36/android.jar
ANDROID_LIBCPP_SO        = $(ANDROID_NDK_HOME)/toolchains/llvm/prebuilt/$(ANDROID_HOST_TAG)/sysroot/usr/lib/aarch64-linux-android/libc++_shared.so

ifeq ($(HOST_OS),Windows)
    ANDROID_D8       = "$(subst /,\,$(ANDROID_BUILD_TOOLS)/d8.bat)"
    ANDROID_AAPT2    = "$(subst /,\,$(ANDROID_BUILD_TOOLS)/aapt2.exe)"
    MICHELLE_BIN     = $(ROOT_BUILD_DIR)/tool-chine/Girigara-Inmon-Shadow-Michelle/win64/Girigara-Inmon-Shadow-Michelle.exe
    MICHELLE_CMD     = "$(subst /,\,$(MICHELLE_BIN))"
    MICHELLE_TARGET  = win64
else
    ANDROID_D8       = $(ANDROID_BUILD_TOOLS)/d8
    ANDROID_AAPT2    = $(ANDROID_BUILD_TOOLS)/aapt2
    MICHELLE_BIN     = $(ROOT_BUILD_DIR)/tool-chine/Girigara-Inmon-Shadow-Michelle/linux/Girigara-Inmon-Shadow-Michelle
    MICHELLE_CMD     = $(MICHELLE_BIN)
    MICHELLE_TARGET  = linux
endif

ANDROID_PROVIDER_PKG          = com.hahenru.enging.girigara.v1.official.provider
ANDROID_PROVIDER_OUT_DIR      = $(ROOT_BUILD_DIR)/Provider/$(ANDROID_ABI)
ANDROID_PROVIDER_STAGE        = $(ROOT_BUILD_DIR)/Provider/apk_stage
ANDROID_PROVIDER_JAVA_CLASSES = $(ROOT_BUILD_DIR)/Provider/java_classes
ANDROID_PROVIDER_KEYSTORE     = $(ROOT_BUILD_DIR)/Provider/provider_debug.p12
ANDROID_PROVIDER_KEY_PASS    ?= android
ANDROID_PROVIDER_KEY_SEED    ?= GirigaraProviderDebugSeed_2026
ANDROID_PROVIDER_LINEAGE     ?=
ANDROID_PROVIDER_APK_UNSIGNED = $(ROOT_BUILD_DIR)/Provider/$(ANDROID_PROVIDER_PKG)-unsigned.apk
ANDROID_PROVIDER_APK_ALIGNED  = $(ROOT_BUILD_DIR)/Provider/$(ANDROID_PROVIDER_PKG)-aligned.apk
ANDROID_PROVIDER_APK_SIGNED   = $(ROOT_BUILD_DIR)/Provider/$(ANDROID_PROVIDER_PKG)-debug.apk

ANDROID_PROVIDER_ENUM_OBJ     = $(ANDROID_PROVIDER_OUT_DIR)/obj/ProviderLibraryEnumerator.o
ANDROID_PROVIDER_LIB_FANCHFE  = $(ANDROID_PROVIDER_OUT_DIR)/libfanchfe.so
ANDROID_PROVIDER_LIB_AKIRA    = $(ANDROID_PROVIDER_OUT_DIR)/libakira.so
ANDROID_PROVIDER_LIB_NORYK    = $(ANDROID_PROVIDER_OUT_DIR)/libnoryk.so

ANDROID_PROVIDER_LDFLAGS        = $(ANDROID_LDFLAGS) -Wl,-rpath,'$$ORIGIN'
ANDROID_PROVIDER_SERVER_LDFLAGS = $(ANDROID_SERVER_LDFLAGS) -Wl,-rpath,'$$ORIGIN'

DEPS += $(ANDROID_PROVIDER_ENUM_OBJ:.o=.d)

$(MICHELLE_BIN):
	$(MAKE) -C tool-chine/Girigara-Inmon-Shadow-Michelle BUILD_DIR="$(CURDIR)/$(ROOT_BUILD_DIR)/tool-chine/Girigara-Inmon-Shadow-Michelle" $(MICHELLE_TARGET)

$(ANDROID_PROVIDER_ENUM_OBJ): $(PROVIDER_DIR)/src/ProviderLibraryEnumerator.cpp
	$(call ANDROID_MKDIR,$(dir $@))
	$(ANDROID_CXX) $(ANDROID_CXXFLAGS) -I./$(PROVIDER_DIR)/include -DGIRIGARA_PROVIDER_BUILD -c $< -o $@

$(ANDROID_PROVIDER_LIB_FANCHFE): $(ANDROID_LIB_FANCHFE_OBJS) $(ANDROID_PROVIDER_ENUM_OBJ)
	$(call ANDROID_MKDIR,$(dir $@))
	$(ANDROID_CXX) $(ANDROID_LIB_FANCHFE_OBJS) $(ANDROID_PROVIDER_ENUM_OBJ) -o $@ $(ANDROID_PROVIDER_LDFLAGS)

$(ANDROID_PROVIDER_LIB_AKIRA): $(ANDROID_LIB_AKIRA_OBJS) $(ANDROID_PROVIDER_ENUM_OBJ)
	$(call ANDROID_MKDIR,$(dir $@))
	$(ANDROID_CXX) $(ANDROID_LIB_AKIRA_OBJS) $(ANDROID_PROVIDER_ENUM_OBJ) -o $@ $(ANDROID_PROVIDER_LDFLAGS)

$(ANDROID_PROVIDER_LIB_NORYK): $(ANDROID_LIB_NORYK_OBJS) $(ANDROID_PROVIDER_ENUM_OBJ)
	$(call ANDROID_MKDIR,$(dir $@))
	$(ANDROID_CXX) $(ANDROID_LIB_NORYK_OBJS) $(ANDROID_PROVIDER_ENUM_OBJ) -o $@ $(ANDROID_PROVIDER_SERVER_LDFLAGS)

android-provider-libs: $(SPV_SHADERS) $(ANDROID_PROVIDER_LIB_FANCHFE) $(ANDROID_PROVIDER_LIB_AKIRA) $(ANDROID_PROVIDER_LIB_NORYK)

$(ANDROID_PROVIDER_KEYSTORE): $(MICHELLE_BIN)
	$(call ANDROID_MKDIR,$(dir $@))
	$(MICHELLE_CMD) gen-debug $@ $(ANDROID_PROVIDER_KEY_PASS) $(ANDROID_PROVIDER_KEY_SEED) "Girigara Provider Debug"

android-provider-apk: android-provider-libs $(MICHELLE_BIN) $(ANDROID_PROVIDER_KEYSTORE)
ifeq ($(HOST_OS),Windows)
	@if exist "$(subst /,\,$(ANDROID_PROVIDER_STAGE))" rmdir /S /Q "$(subst /,\,$(ANDROID_PROVIDER_STAGE))"
	@if exist "$(subst /,\,$(ANDROID_PROVIDER_JAVA_CLASSES))" rmdir /S /Q "$(subst /,\,$(ANDROID_PROVIDER_JAVA_CLASSES))"
	@if exist "$(subst /,\,$(ANDROID_PROVIDER_APK_UNSIGNED))" del /Q "$(subst /,\,$(ANDROID_PROVIDER_APK_UNSIGNED))"
	@if exist "$(subst /,\,$(ANDROID_PROVIDER_APK_ALIGNED))" del /Q "$(subst /,\,$(ANDROID_PROVIDER_APK_ALIGNED))"
	@if exist "$(subst /,\,$(ANDROID_PROVIDER_APK_SIGNED))" del /Q "$(subst /,\,$(ANDROID_PROVIDER_APK_SIGNED))"
	@mkdir "$(subst /,\,$(ANDROID_PROVIDER_STAGE)/lib/$(ANDROID_ABI))"
	@mkdir "$(subst /,\,$(ANDROID_PROVIDER_JAVA_CLASSES))"
	@copy /Y "$(subst /,\,$(ANDROID_PROVIDER_LIB_FANCHFE))" "$(subst /,\,$(ANDROID_PROVIDER_STAGE)/lib/$(ANDROID_ABI))\" >nul
	@copy /Y "$(subst /,\,$(ANDROID_PROVIDER_LIB_AKIRA))" "$(subst /,\,$(ANDROID_PROVIDER_STAGE)/lib/$(ANDROID_ABI))\" >nul
	@copy /Y "$(subst /,\,$(ANDROID_PROVIDER_LIB_NORYK))" "$(subst /,\,$(ANDROID_PROVIDER_STAGE)/lib/$(ANDROID_ABI))\" >nul
	@copy /Y "$(subst /,\,$(ANDROID_LIBCPP_SO))" "$(subst /,\,$(ANDROID_PROVIDER_STAGE)/lib/$(ANDROID_ABI))\" >nul
else
	@rm -rf $(ANDROID_PROVIDER_STAGE) $(ANDROID_PROVIDER_JAVA_CLASSES) $(ANDROID_PROVIDER_APK_UNSIGNED) $(ANDROID_PROVIDER_APK_ALIGNED) $(ANDROID_PROVIDER_APK_SIGNED)
	@mkdir -p $(ANDROID_PROVIDER_STAGE)/lib/$(ANDROID_ABI) \
	          $(ANDROID_PROVIDER_JAVA_CLASSES)
	@cp -f $(ANDROID_PROVIDER_LIB_FANCHFE) $(ANDROID_PROVIDER_STAGE)/lib/$(ANDROID_ABI)/
	@cp -f $(ANDROID_PROVIDER_LIB_AKIRA) $(ANDROID_PROVIDER_STAGE)/lib/$(ANDROID_ABI)/
	@cp -f $(ANDROID_PROVIDER_LIB_NORYK) $(ANDROID_PROVIDER_STAGE)/lib/$(ANDROID_ABI)/
	@cp -f $(ANDROID_LIBCPP_SO) $(ANDROID_PROVIDER_STAGE)/lib/$(ANDROID_ABI)/
endif
	javac --release 11 -cp "$(ANDROID_PLATFORM)" -d $(ANDROID_PROVIDER_JAVA_CLASSES) \
		$(PROVIDER_DIR)/android/java/com/hahenru/enging/girigara/v1/official/provider/ProviderActivity.java
	$(ANDROID_D8) --min-api $(ANDROID_API_MIN) --lib "$(ANDROID_PLATFORM)" \
		--output $(ANDROID_PROVIDER_STAGE) \
		$(ANDROID_PROVIDER_JAVA_CLASSES)/com/hahenru/enging/girigara/v1/official/provider/*.class
	$(ANDROID_AAPT2) link \
		-o $(ANDROID_PROVIDER_APK_UNSIGNED) \
		-I "$(ANDROID_PLATFORM)" \
		--manifest $(PROVIDER_DIR)/android/AndroidManifest.xml
	$(MICHELLE_CMD) pack $(ANDROID_PROVIDER_APK_UNSIGNED) $(ANDROID_PROVIDER_STAGE) $(ANDROID_PROVIDER_APK_ALIGNED)
	$(MICHELLE_CMD) sign-debug $(ANDROID_PROVIDER_KEYSTORE) $(ANDROID_PROVIDER_KEY_PASS) \
		$(ANDROID_PROVIDER_APK_ALIGNED) $(ANDROID_PROVIDER_APK_SIGNED) $(ANDROID_PROVIDER_LINEAGE)
	@echo "==> 已完成純動態庫提供者 APK (v3)：$(ANDROID_PROVIDER_APK_SIGNED)"

.PHONY: android-provider-libs android-provider-apk
