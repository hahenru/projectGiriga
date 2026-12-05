# ==========================================
# [2] Windows 64-bit 交叉編譯設定 (Linux 端執行, build/win64_cross/)
# ==========================================
WIN_CROSS_OUT_DIR        = $(ROOT_BUILD_DIR)/win64_cross
WIN_CROSS_CLIENT_OBJ_DIR = $(WIN_CROSS_OUT_DIR)/obj/Client
WIN_CROSS_SERVER_OBJ_DIR = $(WIN_CROSS_OUT_DIR)/obj/Server
WIN_CROSS_ENGINE_OBJ_DIR = $(WIN_CROSS_OUT_DIR)/obj/Engine

WIN_CROSS_TARGET         = $(WIN_CROSS_OUT_DIR)/projectGIRIGARA.exe
WIN_CROSS_SERVER_TARGET  = $(WIN_CROSS_OUT_DIR)/projectGIRIGARA_server.exe
WIN_CROSS_ENGINE_TARGET  = $(WIN_CROSS_OUT_DIR)/projectGIRIGARA_engine.exe
WIN_CROSS_LIB_FANCHFE    = $(WIN_CROSS_OUT_DIR)/fanchfe.dll
WIN_CROSS_LIB_AKIRA      = $(WIN_CROSS_OUT_DIR)/akira.dll
WIN_CROSS_LIB_NORYK      = $(WIN_CROSS_OUT_DIR)/noryk.dll
PACKAGE_WIN_CROSS        = $(WIN_CROSS_OUT_DIR)/ProjectGirigara_win64_cross.zip

WIN_CROSS_WINDRES = x86_64-w64-mingw32-windres
WIN_CROSS_CXX     = x86_64-w64-mingw32-g++
WIN_CROSS_CC      = x86_64-w64-mingw32-gcc
WIN_CROSS_PREFIX  = /usr/x86_64-w64-mingw32/sys-root/mingw

WIN_CROSS_CXXFLAGS = -O2 -std=c++23 -MMD -MP -I./include -I$(WIN_CROSS_PREFIX)/include/freetype2
WIN_CROSS_CFLAGS   = -O2 -MMD -MP -I./include

WIN_CROSS_COMMON_LIBS = -L$(WIN_CROSS_PREFIX)/lib -static-libgcc -static-libstdc++ -static

WIN_CROSS_LDFLAGS = -mwindows -Wl,--subsystem,windows $(WIN_CROSS_COMMON_LIBS) \
                    -lglfw3 -Wl,-Bdynamic -lvulkan-1 -Wl,-Bstatic -lvk-bootstrap -lole32 -lfreetype -lpng -lminiz -lz -lbz2 \
                    -lgdi32 -limm32 -lpthread -lenet -lws2_32 -liphlpapi -lwinmm

WIN_CROSS_SERVER_LDFLAGS = $(WIN_CROSS_COMMON_LIBS) \
                           -lpthread -lenet -lws2_32 -liphlpapi -lwinmm -lminiz -lz

WIN_CROSS_CLIENT_OBJS = $(patsubst src/%.cpp, $(WIN_CROSS_CLIENT_OBJ_DIR)/%.o, $(filter %.cpp, $(ALL_CLIENT_SRC))) \
                        $(patsubst src/%.c,   $(WIN_CROSS_CLIENT_OBJ_DIR)/%.o, $(filter %.c,   $(ALL_CLIENT_SRC)))
WIN_CROSS_SERVER_OBJS = $(patsubst src/%.cpp, $(WIN_CROSS_SERVER_OBJ_DIR)/%.o, $(filter %.cpp, $(ALL_SERVER_SRC)))
WIN_CROSS_ENGINE_OBJS = $(patsubst src/%.cpp, $(WIN_CROSS_ENGINE_OBJ_DIR)/%.o, $(filter %.cpp, $(ALL_ENGINE_SRC))) \
                        $(patsubst src/%.c,   $(WIN_CROSS_ENGINE_OBJ_DIR)/%.o, $(filter %.c,   $(ALL_ENGINE_SRC)))

WIN_CROSS_LIB_FANCHFE_OBJS = $(patsubst src/%.cpp, $(WIN_CROSS_OUT_DIR)/obj/LibFanchfe/%.o, $(filter %.cpp, $(LIB_FANCHFE_SRC)))
WIN_CROSS_LIB_AKIRA_OBJS   = $(patsubst src/%.cpp, $(WIN_CROSS_OUT_DIR)/obj/LibAkira/%.o,   $(filter %.cpp, $(LIB_AKIRA_SRC)))
WIN_CROSS_LIB_NORYK_OBJS   = $(patsubst src/%.cpp, $(WIN_CROSS_OUT_DIR)/obj/LibNoryk/%.o,   $(filter %.cpp, $(LIB_NORYK_SRC)))

DEPS += $(WIN_CROSS_CLIENT_OBJS:.o=.d) $(WIN_CROSS_SERVER_OBJS:.o=.d) $(WIN_CROSS_ENGINE_OBJS:.o=.d) \
        $(WIN_CROSS_LIB_FANCHFE_OBJS:.o=.d) $(WIN_CROSS_LIB_AKIRA_OBJS:.o=.d) $(WIN_CROSS_LIB_NORYK_OBJS:.o=.d)

win64-all: win64-client win64-server win64-engine copy_assets_win_cross package_win_cross
win64: win64-client copy_assets_win_cross package_win_cross

win64-libs: win64-lib-fanchfe win64-lib-akira win64-lib-noryk

win64-lib-fanchfe: $(SPV_SHADERS) $(WIN_CROSS_LIB_FANCHFE)
$(WIN_CROSS_LIB_FANCHFE): $(WIN_CROSS_LIB_FANCHFE_OBJS)
	@mkdir -p $(dir $@)
	$(WIN_CROSS_CXX) -shared $(WIN_CROSS_LIB_FANCHFE_OBJS) -o $@ -Wl,--export-all-symbols -Wl,--exclude-libs,ALL -Wl,--out-implib,$(WIN_CROSS_OUT_DIR)/libfanchfe.dll.a $(WIN_CROSS_LDFLAGS)

$(WIN_CROSS_OUT_DIR)/obj/LibFanchfe/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(WIN_CROSS_CXX) $(WIN_CROSS_CXXFLAGS) -DGIRIGARA_BUILD_SHARED -c $< -o $@

win64-lib-akira: $(SPV_SHADERS) $(WIN_CROSS_LIB_AKIRA)
$(WIN_CROSS_LIB_AKIRA): $(WIN_CROSS_LIB_AKIRA_OBJS)
	@mkdir -p $(dir $@)
	$(WIN_CROSS_CXX) -shared $(WIN_CROSS_LIB_AKIRA_OBJS) -o $@ -Wl,--out-implib,$(WIN_CROSS_OUT_DIR)/libakira.dll.a $(WIN_CROSS_LDFLAGS)

$(WIN_CROSS_OUT_DIR)/obj/LibAkira/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(WIN_CROSS_CXX) $(WIN_CROSS_CXXFLAGS) -DGIRIGARA_PURE_CLIENT -DGIRIGARA_BUILD_SHARED -c $< -o $@

win64-lib-noryk: $(WIN_CROSS_LIB_NORYK)
$(WIN_CROSS_LIB_NORYK): $(WIN_CROSS_LIB_NORYK_OBJS)
	@mkdir -p $(dir $@)
	$(WIN_CROSS_CXX) -shared $(WIN_CROSS_LIB_NORYK_OBJS) -o $@ -Wl,--out-implib,$(WIN_CROSS_OUT_DIR)/libnoryk.dll.a $(WIN_CROSS_SERVER_LDFLAGS)

$(WIN_CROSS_OUT_DIR)/obj/LibNoryk/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(WIN_CROSS_CXX) $(WIN_CROSS_CXXFLAGS) -DGIRIGARA_SERVER -DGIRIGARA_BUILD_SHARED -c $< -o $@

$(WIN_CROSS_CLIENT_OBJ_DIR)/GirigaraRC.o: Girigara.rc
	@mkdir -p $(dir $@)
	$(WIN_CROSS_WINDRES) $< -o $@

win64-client: $(SPV_SHADERS) $(WIN_CROSS_TARGET)
$(WIN_CROSS_TARGET): $(WIN_CROSS_CLIENT_OBJS) $(WIN_CROSS_CLIENT_OBJ_DIR)/GirigaraRC.o
	@mkdir -p $(dir $@)
	$(WIN_CROSS_CXX) $(WIN_CROSS_CLIENT_OBJS) $(WIN_CROSS_CLIENT_OBJ_DIR)/GirigaraRC.o -o $@ $(WIN_CROSS_LDFLAGS)

$(WIN_CROSS_CLIENT_OBJ_DIR)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(WIN_CROSS_CXX) $(WIN_CROSS_CXXFLAGS) -c $< -o $@

$(WIN_CROSS_CLIENT_OBJ_DIR)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(WIN_CROSS_CC) $(WIN_CROSS_CFLAGS) -c $< -o $@

win64-server: $(WIN_CROSS_SERVER_TARGET)
$(WIN_CROSS_SERVER_TARGET): $(WIN_CROSS_SERVER_OBJS)
	@mkdir -p $(dir $@)
	$(WIN_CROSS_CXX) $(WIN_CROSS_SERVER_OBJS) -o $@ $(WIN_CROSS_SERVER_LDFLAGS)

$(WIN_CROSS_SERVER_OBJ_DIR)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(WIN_CROSS_CXX) $(WIN_CROSS_CXXFLAGS) -DGIRIGARA_SERVER -c $< -o $@

win64-engine: $(SPV_SHADERS) $(WIN_CROSS_ENGINE_TARGET)
$(WIN_CROSS_ENGINE_TARGET): $(WIN_CROSS_ENGINE_OBJS) $(WIN_CROSS_CLIENT_OBJ_DIR)/GirigaraRC.o
	@mkdir -p $(dir $@)
	$(WIN_CROSS_CXX) $(WIN_CROSS_ENGINE_OBJS) $(WIN_CROSS_CLIENT_OBJ_DIR)/GirigaraRC.o -o $@ $(WIN_CROSS_LDFLAGS)

$(WIN_CROSS_ENGINE_OBJ_DIR)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(WIN_CROSS_CXX) $(WIN_CROSS_CXXFLAGS) -c $< -o $@

$(WIN_CROSS_ENGINE_OBJ_DIR)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(WIN_CROSS_CC) $(WIN_CROSS_CFLAGS) -c $< -o $@

copy_assets_win_cross: $(SPV_SHADERS)
	@mkdir -p $(WIN_CROSS_OUT_DIR)
	@rm -rf $(WIN_CROSS_OUT_DIR)/$(ASSETS_DIR)
	@cp -r $(ASSETS_DIR) $(WIN_CROSS_OUT_DIR)/

package_win_cross: $(WIN_CROSS_TARGET) $(WIN_CROSS_SERVER_TARGET) $(WIN_CROSS_ENGINE_TARGET) copy_assets_win_cross
	@echo "==> 壓縮 Windows 交叉編譯完整發布包至 $(PACKAGE_WIN_CROSS)..."
	@rm -f $(PACKAGE_WIN_CROSS)
	@cd $(WIN_CROSS_OUT_DIR) && zip -rq $(notdir $(PACKAGE_WIN_CROSS)) \
		$(notdir $(WIN_CROSS_TARGET)) $(notdir $(WIN_CROSS_SERVER_TARGET)) $(notdir $(WIN_CROSS_ENGINE_TARGET)) $(ASSETS_DIR)

.PHONY: win64-all win64 win64-client win64-server win64-engine \
        win64-libs win64-lib-fanchfe win64-lib-akira win64-lib-noryk \
        copy_assets_win_cross package_win_cross
