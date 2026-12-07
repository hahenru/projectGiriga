# ==========================================
# [5] Android 純動態庫提供者 APK (com.hahenru.enging.girigara.v1.official.provider)
#     所有提供者原始碼位於 Provider/，僅此版本匯出 GirigaraProvider::enumerateLibraries
# ==========================================
PROVIDER_DIR             = Provider
ANDROID_BUILD_TOOLS     := $(if $(wildcard $(subst \,/,$(ANDROID_BUILD_TOOLS))/aapt2*),$(subst \,/,$(ANDROID_BUILD_TOOLS)),$(firstword $(wildcard $(ANDROID_HOME)/build-tools/*)))
ANDROID_PLATFORM        ?= $(ANDROID_HOME)/platforms/android-36/android.jar
ANDROID_LIBCPP_SO        = $(ANDROID_NDK_HOME)/toolchains/llvm/prebuilt/$(ANDROID_HOST_TAG)/sysroot/usr/lib/aarch64-linux-android/libc++_shared.so

ifeq ($(HOST_OS),Windows)
    ANDROID_D8        = "$(subst /,\,$(ANDROID_BUILD_TOOLS)/d8.bat)"
    ANDROID_AAPT2     = "$(subst /,\,$(ANDROID_BUILD_TOOLS)/aapt2.exe)"
    ANDROID_ZIPALIGN  = "$(subst /,\,$(ANDROID_BUILD_TOOLS)/zipalign.exe)"
    ANDROID_APKSIGNER = "$(subst /,\,$(ANDROID_BUILD_TOOLS)/apksigner.bat)"
else
    ANDROID_D8        = $(ANDROID_BUILD_TOOLS)/d8
    ANDROID_AAPT2     = $(ANDROID_BUILD_TOOLS)/aapt2
    ANDROID_ZIPALIGN  = $(ANDROID_BUILD_TOOLS)/zipalign
    ANDROID_APKSIGNER = $(ANDROID_BUILD_TOOLS)/apksigner
endif

ANDROID_PROVIDER_PKG          = com.hahenru.enging.girigara.v1.official.provider
ANDROID_PROVIDER_OUT_DIR      = $(ROOT_BUILD_DIR)/Provider/$(ANDROID_ABI)
ANDROID_PROVIDER_STAGE        = $(ROOT_BUILD_DIR)/Provider/apk_stage
ANDROID_PROVIDER_KEYSTORE     = $(ROOT_BUILD_DIR)/Provider/provider_debug.keystore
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

$(ANDROID_PROVIDER_KEYSTORE):
	$(call ANDROID_MKDIR,$(dir $@))
	keytool -genkeypair -v -keystore $@ -storepass android -alias androiddebugkey \
		-keypass android -keyalg RSA -keysize 2048 -validity 10000 \
		-dname "CN=Android Debug,O=Android,C=US"

android-provider-apk: android-provider-libs $(ANDROID_PROVIDER_KEYSTORE)
ifeq ($(HOST_OS),Windows)
	@if exist "$(subst /,\,$(ANDROID_PROVIDER_STAGE))" rmdir /S /Q "$(subst /,\,$(ANDROID_PROVIDER_STAGE))"
	@if exist "$(subst /,\,$(ANDROID_PROVIDER_APK_UNSIGNED))" del /Q "$(subst /,\,$(ANDROID_PROVIDER_APK_UNSIGNED))"
	@if exist "$(subst /,\,$(ANDROID_PROVIDER_APK_ALIGNED))" del /Q "$(subst /,\,$(ANDROID_PROVIDER_APK_ALIGNED))"
	@if exist "$(subst /,\,$(ANDROID_PROVIDER_APK_SIGNED))" del /Q "$(subst /,\,$(ANDROID_PROVIDER_APK_SIGNED))"
	@mkdir "$(subst /,\,$(ANDROID_PROVIDER_STAGE)/lib/$(ANDROID_ABI))"
	@mkdir "$(subst /,\,$(ANDROID_PROVIDER_STAGE)/java_classes)"
	@copy /Y "$(subst /,\,$(ANDROID_PROVIDER_LIB_FANCHFE))" "$(subst /,\,$(ANDROID_PROVIDER_STAGE)/lib/$(ANDROID_ABI))\" >nul
	@copy /Y "$(subst /,\,$(ANDROID_PROVIDER_LIB_AKIRA))" "$(subst /,\,$(ANDROID_PROVIDER_STAGE)/lib/$(ANDROID_ABI))\" >nul
	@copy /Y "$(subst /,\,$(ANDROID_PROVIDER_LIB_NORYK))" "$(subst /,\,$(ANDROID_PROVIDER_STAGE)/lib/$(ANDROID_ABI))\" >nul
	@copy /Y "$(subst /,\,$(ANDROID_LIBCPP_SO))" "$(subst /,\,$(ANDROID_PROVIDER_STAGE)/lib/$(ANDROID_ABI))\" >nul
else
	@rm -rf $(ANDROID_PROVIDER_STAGE) $(ANDROID_PROVIDER_APK_UNSIGNED) $(ANDROID_PROVIDER_APK_ALIGNED) $(ANDROID_PROVIDER_APK_SIGNED)
	@mkdir -p $(ANDROID_PROVIDER_STAGE)/lib/$(ANDROID_ABI) \
	          $(ANDROID_PROVIDER_STAGE)/java_classes
	@cp -f $(ANDROID_PROVIDER_LIB_FANCHFE) $(ANDROID_PROVIDER_STAGE)/lib/$(ANDROID_ABI)/
	@cp -f $(ANDROID_PROVIDER_LIB_AKIRA) $(ANDROID_PROVIDER_STAGE)/lib/$(ANDROID_ABI)/
	@cp -f $(ANDROID_PROVIDER_LIB_NORYK) $(ANDROID_PROVIDER_STAGE)/lib/$(ANDROID_ABI)/
	@cp -f $(ANDROID_LIBCPP_SO) $(ANDROID_PROVIDER_STAGE)/lib/$(ANDROID_ABI)/
endif
	javac --release 11 -cp "$(ANDROID_PLATFORM)" -d $(ANDROID_PROVIDER_STAGE)/java_classes \
		$(PROVIDER_DIR)/android/java/com/hahenru/enging/girigara/v1/official/provider/ProviderActivity.java
	$(ANDROID_D8) --min-api $(ANDROID_API_MIN) --lib "$(ANDROID_PLATFORM)" \
		--output $(ANDROID_PROVIDER_STAGE) \
		$(ANDROID_PROVIDER_STAGE)/java_classes/com/hahenru/enging/girigara/v1/official/provider/*.class
	$(ANDROID_AAPT2) link \
		-o $(ANDROID_PROVIDER_APK_UNSIGNED) \
		-I "$(ANDROID_PLATFORM)" \
		--manifest $(PROVIDER_DIR)/android/AndroidManifest.xml
	cd $(ANDROID_PROVIDER_STAGE) && zip -q -r ../$(notdir $(ANDROID_PROVIDER_APK_UNSIGNED)) lib/ classes.dex
	$(ANDROID_ZIPALIGN) -f -p 4 $(ANDROID_PROVIDER_APK_UNSIGNED) $(ANDROID_PROVIDER_APK_ALIGNED)
	$(ANDROID_APKSIGNER) sign \
		--ks $(ANDROID_PROVIDER_KEYSTORE) \
		--ks-pass pass:android \
		--key-pass pass:android \
		--out $(ANDROID_PROVIDER_APK_SIGNED) \
		$(ANDROID_PROVIDER_APK_ALIGNED)
	@echo "==> 已完成純動態庫提供者 APK：$(ANDROID_PROVIDER_APK_SIGNED)"

.PHONY: android-provider-libs android-provider-apk
