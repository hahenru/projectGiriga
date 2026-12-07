# ==========================================
# [3] Windows 原生編譯設定 (MinGW-w64, Windows CMD 執行, build/win64_native/)
# ==========================================
WIN_NAT_OUT_DIR         = $(ROOT_BUILD_DIR)/win64_native
WIN_NAT_CLIENT_OBJ_DIR  = $(WIN_NAT_OUT_DIR)/obj/Client
WIN_NAT_SERVER_OBJ_DIR  = $(WIN_NAT_OUT_DIR)/obj/Server
WIN_NAT_ENGINE_OBJ_DIR  = $(WIN_NAT_OUT_DIR)/obj/Engine

WIN_NAT_TARGET          = $(WIN_NAT_OUT_DIR)/projectGIRIGARA.exe
WIN_NAT_SERVER_TARGET   = $(WIN_NAT_OUT_DIR)/projectGIRIGARA_server.exe
WIN_NAT_ENGINE_TARGET   = $(WIN_NAT_OUT_DIR)/projectGIRIGARA_engine.exe
WIN_NAT_LIB_FANCHFE     = $(WIN_NAT_OUT_DIR)/fanchfe.dll
WIN_NAT_LIB_AKIRA       = $(WIN_NAT_OUT_DIR)/akira.dll
WIN_NAT_LIB_NORYK       = $(WIN_NAT_OUT_DIR)/noryk.dll
PACKAGE_WIN_NAT         = $(WIN_NAT_OUT_DIR)/ProjectGirigara_win64_native.zip

WIN_NAT_SYSROOT  ?= $(if $(CXX_PATH),$(subst \,/,$(CXX_PATH))/x86-64,)
WIN_NAT_INC_FLAGS = $(if $(WIN_NAT_SYSROOT),-I"$(WIN_NAT_SYSROOT)/include" -I"$(WIN_NAT_SYSROOT)/include/freetype2")
WIN_NAT_LIB_FLAGS = $(if $(WIN_NAT_SYSROOT),-L"$(WIN_NAT_SYSROOT)/lib")

WIN_NAT_WINDRES  = windres
WIN_NAT_CXX      = g++
WIN_NAT_CC       = gcc
WIN_NAT_CXXFLAGS = -g -std=c++23 -MMD -MP -I./include -I"$(VULKAN_SDK)/Include" -I"$(VULKAN_SDK)/Include/vma" $(WIN_NAT_INC_FLAGS)
WIN_NAT_CFLAGS   = -g -MMD -MP -I./include $(WIN_NAT_INC_FLAGS)

WIN_NAT_DLL_LDFLAGS = -L"$(VULKAN_SDK)/Lib" $(WIN_NAT_LIB_FLAGS) \
                      -lglfw3 -lvulkan-1 -lvk-bootstrap -lfreetype -lgdi32 -lpthread -lole32 \
                      -lenet -lws2_32 -liphlpapi -lwinmm -lminiz

WIN_NAT_LDFLAGS = -mwindows -Wl,--subsystem,windows $(WIN_NAT_DLL_LDFLAGS)

WIN_NAT_SERVER_LDFLAGS = $(WIN_NAT_LIB_FLAGS) -lpthread -lenet -lws2_32 -liphlpapi -lwinmm -lminiz

WIN_NAT_CLIENT_OBJS = $(patsubst src/%.cpp, $(WIN_NAT_CLIENT_OBJ_DIR)/%.o, $(filter %.cpp, $(ALL_CLIENT_SRC))) \
                      $(patsubst src/%.c,   $(WIN_NAT_CLIENT_OBJ_DIR)/%.o, $(filter %.c,   $(ALL_CLIENT_SRC)))
WIN_NAT_SERVER_OBJS = $(patsubst src/%.cpp, $(WIN_NAT_SERVER_OBJ_DIR)/%.o, $(filter %.cpp, $(ALL_SERVER_SRC)))
WIN_NAT_ENGINE_OBJS = $(patsubst src/%.cpp, $(WIN_NAT_ENGINE_OBJ_DIR)/%.o, $(filter %.cpp, $(ALL_ENGINE_SRC))) \
                      $(patsubst src/%.c,   $(WIN_NAT_ENGINE_OBJ_DIR)/%.o, $(filter %.c,   $(ALL_ENGINE_SRC)))

WIN_NAT_LIB_FANCHFE_OBJS = $(patsubst src/%.cpp, $(WIN_NAT_OUT_DIR)/obj/LibFanchfe/%.o, $(filter %.cpp, $(LIB_FANCHFE_SRC)))
WIN_NAT_LIB_AKIRA_OBJS   = $(patsubst src/%.cpp, $(WIN_NAT_OUT_DIR)/obj/LibAkira/%.o,   $(filter %.cpp, $(LIB_AKIRA_SRC)))
WIN_NAT_LIB_NORYK_OBJS   = $(patsubst src/%.cpp, $(WIN_NAT_OUT_DIR)/obj/LibNoryk/%.o,   $(filter %.cpp, $(LIB_NORYK_SRC)))

DEPS += $(WIN_NAT_CLIENT_OBJS:.o=.d) $(WIN_NAT_SERVER_OBJS:.o=.d) $(WIN_NAT_ENGINE_OBJS:.o=.d) \
        $(WIN_NAT_LIB_FANCHFE_OBJS:.o=.d) $(WIN_NAT_LIB_AKIRA_OBJS:.o=.d) $(WIN_NAT_LIB_NORYK_OBJS:.o=.d)

win64-native-all: win64-native-client win64-native-server win64-native-engine copy_assets_win_nat package_win_nat
win64-native: win64-native-client copy_assets_win_nat package_win_nat

win64-native-libs: win64-native-lib-fanchfe win64-native-lib-akira win64-native-lib-noryk

win64-native-lib-fanchfe: $(SPV_SHADERS) $(WIN_NAT_LIB_FANCHFE)
$(WIN_NAT_LIB_FANCHFE): $(WIN_NAT_LIB_FANCHFE_OBJS)
	@if not exist "$(subst /,\,$(dir $@))" mkdir "$(subst /,\,$(dir $@))"
	$(WIN_NAT_CXX) -shared $(WIN_NAT_LIB_FANCHFE_OBJS) -o $@ -Wl,--export-all-symbols -Wl,--exclude-libs,ALL -Wl,--out-implib,$(WIN_NAT_OUT_DIR)/libfanchfe.dll.a $(WIN_NAT_DLL_LDFLAGS)

$(WIN_NAT_OUT_DIR)/obj/LibFanchfe/%.o: src/%.cpp
	@if not exist "$(subst /,\,$(dir $@))" mkdir "$(subst /,\,$(dir $@))"
	$(WIN_NAT_CXX) $(WIN_NAT_CXXFLAGS) -DGIRIGARA_BUILD_SHARED -c $< -o $@

win64-native-lib-akira: $(SPV_SHADERS) $(WIN_NAT_LIB_AKIRA)
$(WIN_NAT_LIB_AKIRA): $(WIN_NAT_LIB_AKIRA_OBJS)
	@if not exist "$(subst /,\,$(dir $@))" mkdir "$(subst /,\,$(dir $@))"
	$(WIN_NAT_CXX) -shared $(WIN_NAT_LIB_AKIRA_OBJS) -o $@ -Wl,--out-implib,$(WIN_NAT_OUT_DIR)/libakira.dll.a $(WIN_NAT_DLL_LDFLAGS)

$(WIN_NAT_OUT_DIR)/obj/LibAkira/%.o: src/%.cpp
	@if not exist "$(subst /,\,$(dir $@))" mkdir "$(subst /,\,$(dir $@))"
	$(WIN_NAT_CXX) $(WIN_NAT_CXXFLAGS) -DGIRIGARA_PURE_CLIENT -DGIRIGARA_BUILD_SHARED -c $< -o $@

win64-native-lib-noryk: $(WIN_NAT_LIB_NORYK)
$(WIN_NAT_LIB_NORYK): $(WIN_NAT_LIB_NORYK_OBJS)
	@if not exist "$(subst /,\,$(dir $@))" mkdir "$(subst /,\,$(dir $@))"
	$(WIN_NAT_CXX) -shared $(WIN_NAT_LIB_NORYK_OBJS) -o $@ -Wl,--out-implib,$(WIN_NAT_OUT_DIR)/libnoryk.dll.a $(WIN_NAT_SERVER_LDFLAGS)

$(WIN_NAT_OUT_DIR)/obj/LibNoryk/%.o: src/%.cpp
	@if not exist "$(subst /,\,$(dir $@))" mkdir "$(subst /,\,$(dir $@))"
	$(WIN_NAT_CXX) $(WIN_NAT_CXXFLAGS) -DGIRIGARA_SERVER -DGIRIGARA_BUILD_SHARED -c $< -o $@

$(WIN_NAT_CLIENT_OBJ_DIR)/GirigaraRC.o: Girigara.rc
	@if not exist "$(subst /,\,$(dir $@))" mkdir "$(subst /,\,$(dir $@))"
	$(WIN_NAT_WINDRES) $< -o $@

win64-native-client: $(SPV_SHADERS) $(WIN_NAT_TARGET)
$(WIN_NAT_TARGET): $(WIN_NAT_CLIENT_OBJS) $(WIN_NAT_CLIENT_OBJ_DIR)/GirigaraRC.o
	@if not exist "$(subst /,\,$(dir $@))" mkdir "$(subst /,\,$(dir $@))"
	@echo [LD] 連結客戶端 $@ ...
	$(WIN_NAT_CXX) $(WIN_NAT_CLIENT_OBJS) $(WIN_NAT_CLIENT_OBJ_DIR)/GirigaraRC.o -o $@ $(WIN_NAT_LDFLAGS)

$(WIN_NAT_CLIENT_OBJ_DIR)/%.o: src/%.cpp
	@if not exist "$(subst /,\,$(dir $@))" mkdir "$(subst /,\,$(dir $@))"
	$(WIN_NAT_CXX) $(WIN_NAT_CXXFLAGS) -c $< -o $@

$(WIN_NAT_CLIENT_OBJ_DIR)/%.o: src/%.c
	@if not exist "$(subst /,\,$(dir $@))" mkdir "$(subst /,\,$(dir $@))"
	$(WIN_NAT_CC) $(WIN_NAT_CFLAGS) -c $< -o $@

win64-native-server: $(WIN_NAT_SERVER_TARGET)
$(WIN_NAT_SERVER_TARGET): $(WIN_NAT_SERVER_OBJS)
	@if not exist "$(subst /,\,$(dir $@))" mkdir "$(subst /,\,$(dir $@))"
	@echo [LD] 連結伺服器 $@ ...
	$(WIN_NAT_CXX) $(WIN_NAT_SERVER_OBJS) -o $@ $(WIN_NAT_SERVER_LDFLAGS)

$(WIN_NAT_SERVER_OBJ_DIR)/%.o: src/%.cpp
	@if not exist "$(subst /,\,$(dir $@))" mkdir "$(subst /,\,$(dir $@))"
	$(WIN_NAT_CXX) $(WIN_NAT_CXXFLAGS) -DGIRIGARA_SERVER -c $< -o $@

win64-native-engine: $(SPV_SHADERS) $(WIN_NAT_ENGINE_TARGET)
$(WIN_NAT_ENGINE_TARGET): $(WIN_NAT_ENGINE_OBJS) $(WIN_NAT_CLIENT_OBJ_DIR)/GirigaraRC.o
	@if not exist "$(subst /,\,$(dir $@))" mkdir "$(subst /,\,$(dir $@))"
	$(WIN_NAT_CXX) $(WIN_NAT_CXXFLAGS) -o $@ $^ $(WIN_NAT_LDFLAGS)

$(WIN_NAT_ENGINE_OBJ_DIR)/%.o: src/%.cpp
	@if not exist "$(subst /,\,$(dir $@))" mkdir "$(subst /,\,$(dir $@))"
	$(WIN_NAT_CXX) $(WIN_NAT_CXXFLAGS) -c $< -o $@

$(WIN_NAT_ENGINE_OBJ_DIR)/%.o: src/%.c
	@if not exist "$(subst /,\,$(dir $@))" mkdir "$(subst /,\,$(dir $@))"
	$(WIN_NAT_CC) $(WIN_NAT_CFLAGS) -c $< -o $@

copy_assets_win_nat: $(SPV_SHADERS)
	@if not exist "$(subst /,\,$(WIN_NAT_OUT_DIR))" mkdir "$(subst /,\,$(WIN_NAT_OUT_DIR))"
	@if exist "$(subst /,\,$(WIN_NAT_OUT_DIR)\$(ASSETS_DIR))" rmdir /S /Q "$(subst /,\,$(WIN_NAT_OUT_DIR)\$(ASSETS_DIR))"
	@xcopy /E /I /Q /Y $(ASSETS_DIR) "$(subst /,\,$(WIN_NAT_OUT_DIR)\$(ASSETS_DIR))" >nul

package_win_nat: $(WIN_NAT_TARGET) $(WIN_NAT_SERVER_TARGET) $(WIN_NAT_ENGINE_TARGET) copy_assets_win_nat
	@echo [PACKAGE] 打包 Windows 原生完整發布包至 $(PACKAGE_WIN_NAT) ...
	@if exist "$(subst /,\,$(PACKAGE_WIN_NAT))" del /Q "$(subst /,\,$(PACKAGE_WIN_NAT))"
	@cd $(subst /,\,$(WIN_NAT_OUT_DIR)) && tar -a -c -f "$(notdir $(PACKAGE_WIN_NAT))" \
		$(notdir $(WIN_NAT_TARGET)) $(notdir $(WIN_NAT_SERVER_TARGET)) $(notdir $(WIN_NAT_ENGINE_TARGET)) $(ASSETS_DIR)
	@echo [OK] Windows 原生發布包打包完成！

.PHONY: win64-native-all win64-native win64-native-client win64-native-server win64-native-engine \
        win64-native-libs win64-native-lib-fanchfe win64-native-lib-akira win64-native-lib-noryk \
        copy_assets_win_nat package_win_nat
