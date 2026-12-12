# ==========================================
# [1] Linux 原生建置設定 (build/linux/) + RPM / Flatpak
# ==========================================
LINUX_OUT_DIR             = $(ROOT_BUILD_DIR)/linux
LINUX_CLIENT_OBJ_DIR      = $(LINUX_OUT_DIR)/obj/Client
LINUX_PURE_CLIENT_OBJ_DIR = $(LINUX_OUT_DIR)/obj/PureClient
LINUX_SERVER_OBJ_DIR      = $(LINUX_OUT_DIR)/obj/Server
LINUX_ENGINE_OBJ_DIR      = $(LINUX_OUT_DIR)/obj/Engine

LINUX_TARGET              = $(LINUX_OUT_DIR)/projectGIRIGARA
LINUX_PURE_CLIENT_TARGET  = $(LINUX_OUT_DIR)/projectGIRIGARA_pure_client
LINUX_SERVER_TARGET       = $(LINUX_OUT_DIR)/projectGIRIGARA_server
LINUX_ENGINE_TARGET       = $(LINUX_OUT_DIR)/projectGIRIGARA_engine
LINUX_LIB_FANCHFE         = $(LINUX_OUT_DIR)/libfanchfe.so
LINUX_LIB_AKIRA           = $(LINUX_OUT_DIR)/libakira.so
LINUX_LIB_NORYK           = $(LINUX_OUT_DIR)/libnoryk.so
PACKAGE_LINUX             = $(LINUX_OUT_DIR)/ProjectGirigara_linux.tar.gz

CXX = g++
CC  = gcc
CXXFLAGS = -O2 -std=c++23 -MMD -MP -fPIC -I./include $(shell pkg-config --cflags freetype2 miniz vulkan 2>/dev/null)
CFLAGS   = -O2 -MMD -MP -fPIC -I./include

LINUX_LDFLAGS        = -lglfw -lvulkan -lvk-bootstrap -ldl -lpthread -lasound -lm -lenet $(shell pkg-config --libs freetype2 miniz 2>/dev/null)
LINUX_SERVER_LDFLAGS = -ldl -lpthread -lm -lenet $(shell pkg-config --libs miniz 2>/dev/null)

LINUX_CLIENT_OBJS = $(patsubst src/%.cpp, $(LINUX_CLIENT_OBJ_DIR)/%.o, $(filter %.cpp, $(ALL_CLIENT_SRC))) \
                    $(patsubst src/%.c,   $(LINUX_CLIENT_OBJ_DIR)/%.o, $(filter %.c,   $(ALL_CLIENT_SRC)))
LINUX_PURE_CLIENT_OBJS = $(patsubst src/%.cpp, $(LINUX_PURE_CLIENT_OBJ_DIR)/%.o, $(filter %.cpp, $(ALL_PURE_CLIENT_SRC))) \
                         $(patsubst src/%.c,   $(LINUX_PURE_CLIENT_OBJ_DIR)/%.o, $(filter %.c,   $(ALL_PURE_CLIENT_SRC)))
LINUX_SERVER_OBJS = $(patsubst src/%.cpp, $(LINUX_SERVER_OBJ_DIR)/%.o, $(filter %.cpp, $(ALL_SERVER_SRC)))
LINUX_ENGINE_OBJS = $(patsubst src/%.cpp, $(LINUX_ENGINE_OBJ_DIR)/%.o, $(filter %.cpp, $(ALL_ENGINE_SRC))) \
                    $(patsubst src/%.c,   $(LINUX_ENGINE_OBJ_DIR)/%.o, $(filter %.c,   $(ALL_ENGINE_SRC)))

LINUX_LIB_FANCHFE_OBJS = $(filter-out $(LINUX_CLIENT_OBJ_DIR)/main.o, $(LINUX_CLIENT_OBJS))
LINUX_LIB_AKIRA_OBJS   = $(filter-out $(LINUX_PURE_CLIENT_OBJ_DIR)/main.o, $(LINUX_PURE_CLIENT_OBJS))
LINUX_LIB_NORYK_OBJS   = $(filter-out $(LINUX_SERVER_OBJ_DIR)/main.o, $(LINUX_SERVER_OBJS))

DEPS += $(LINUX_CLIENT_OBJS:.o=.d) $(LINUX_PURE_CLIENT_OBJS:.o=.d) $(LINUX_SERVER_OBJS:.o=.d) $(LINUX_ENGINE_OBJS:.o=.d)

linux-all: linux-client linux-pure-client linux-server linux-engine linux-libs copy_assets_linux package_linux
linux: linux-client copy_assets_linux package_linux

linux-libs: linux-lib-fanchfe linux-lib-akira linux-lib-noryk

linux-lib-fanchfe: $(SPV_SHADERS) $(LINUX_LIB_FANCHFE)
$(LINUX_LIB_FANCHFE): $(LINUX_LIB_FANCHFE_OBJS)
	@mkdir -p $(dir $@)
	$(CXX) -shared $(LINUX_LIB_FANCHFE_OBJS) -o $@ $(LINUX_LDFLAGS)

linux-lib-akira: $(SPV_SHADERS) $(LINUX_LIB_AKIRA)
$(LINUX_LIB_AKIRA): $(LINUX_LIB_AKIRA_OBJS)
	@mkdir -p $(dir $@)
	$(CXX) -shared $(LINUX_LIB_AKIRA_OBJS) -o $@ $(LINUX_LDFLAGS)

linux-lib-noryk: $(LINUX_LIB_NORYK)
$(LINUX_LIB_NORYK): $(LINUX_LIB_NORYK_OBJS)
	@mkdir -p $(dir $@)
	$(CXX) -shared $(LINUX_LIB_NORYK_OBJS) -o $@ $(LINUX_SERVER_LDFLAGS)

linux-client: $(SPV_SHADERS) $(LINUX_TARGET)
$(LINUX_TARGET): $(LINUX_CLIENT_OBJS)
	@mkdir -p $(dir $@)
	$(CXX) $(LINUX_CLIENT_OBJS) -o $@ $(LINUX_LDFLAGS)

$(LINUX_CLIENT_OBJ_DIR)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(LINUX_CLIENT_OBJ_DIR)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

linux-pure-client: $(SPV_SHADERS) $(LINUX_PURE_CLIENT_TARGET)
$(LINUX_PURE_CLIENT_TARGET): $(LINUX_PURE_CLIENT_OBJS)
	@mkdir -p $(dir $@)
	$(CXX) $(LINUX_PURE_CLIENT_OBJS) -o $@ $(LINUX_LDFLAGS)

$(LINUX_PURE_CLIENT_OBJ_DIR)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -DGIRIGARA_PURE_CLIENT -c $< -o $@

$(LINUX_PURE_CLIENT_OBJ_DIR)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -DGIRIGARA_PURE_CLIENT -c $< -o $@

linux-server: $(LINUX_SERVER_TARGET)
$(LINUX_SERVER_TARGET): $(LINUX_SERVER_OBJS)
	@mkdir -p $(dir $@)
	$(CXX) $(LINUX_SERVER_OBJS) -o $@ $(LINUX_SERVER_LDFLAGS)

$(LINUX_SERVER_OBJ_DIR)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -DGIRIGARA_SERVER -c $< -o $@

linux-engine: $(SPV_SHADERS) $(LINUX_ENGINE_TARGET)
$(LINUX_ENGINE_TARGET): $(LINUX_ENGINE_OBJS)
	@mkdir -p $(dir $@)
	$(CXX) $(LINUX_ENGINE_OBJS) -o $@ $(LINUX_LDFLAGS)

$(LINUX_ENGINE_OBJ_DIR)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(LINUX_ENGINE_OBJ_DIR)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

copy_assets_linux: $(SPV_SHADERS)
	@mkdir -p $(LINUX_OUT_DIR)
	@rm -rf $(LINUX_OUT_DIR)/$(ASSETS_DIR)
	@cp -r $(ASSETS_DIR) $(LINUX_OUT_DIR)/

package_linux: $(LINUX_TARGET) $(LINUX_SERVER_TARGET) $(LINUX_ENGINE_TARGET) copy_assets_linux
	@echo "==> 打包 Linux 完整發布包至 $(PACKAGE_LINUX) ..."
	@tar -czf $(PACKAGE_LINUX) -C $(LINUX_OUT_DIR) \
		$(notdir $(LINUX_TARGET)) $(notdir $(LINUX_SERVER_TARGET)) $(notdir $(LINUX_ENGINE_TARGET)) $(ASSETS_DIR)

# ==========================================
# RPM / Flatpak 打包目標 (Linux 專用)
# ==========================================
rpm:
	@mkdir -p ~/rpmbuild/SOURCES ~/rpmbuild/SPECS
	@git archive --format=tar.gz --prefix=ProjectGirigara-$(VERSION)/ -o ~/rpmbuild/SOURCES/ProjectGirigara-$(VERSION).tar.gz HEAD
	@cp ProjectGirigara.spec ~/rpmbuild/SPECS/
	@rpmbuild -ba ~/rpmbuild/SPECS/ProjectGirigara.spec

FLATPAK_ID        = com.hahenru.girigara
FLATPAK_MANIFEST  = $(FLATPAK_ID).yaml
FLATPAK_BUILD_DIR = build-flatpak
FLATPAK_REPO      = repo
FLATPAK_BUNDLE    = $(ROOT_BUILD_DIR)/$(FLATPAK_ID).flatpak

flatpak-install:
	@echo "==> 使用 flatpak-builder 編譯並安裝到本地..."
	flatpak-builder --user --install --force-clean $(FLATPAK_BUILD_DIR) $(FLATPAK_MANIFEST)

flatpak:
	@mkdir -p $(ROOT_BUILD_DIR)
	@echo "==> 編譯 Flatpak 儲存庫..."
	flatpak-builder --jobs=$(shell nproc) --repo=$(FLATPAK_REPO) --force-clean $(FLATPAK_BUILD_DIR) $(FLATPAK_MANIFEST)
	@echo "==> 匯出獨立安裝包至 $(FLATPAK_BUNDLE)..."
	flatpak build-bundle $(FLATPAK_REPO) $(FLATPAK_BUNDLE) $(FLATPAK_ID)
	@echo "==> Flatpak 打包完成！"

.PHONY: linux-all linux linux-client linux-pure-client linux-server linux-engine \
        linux-libs linux-lib-fanchfe linux-lib-akira linux-lib-noryk \
        copy_assets_linux package_linux rpm flatpak flatpak-install
