# ==========================================
# Project Girigara - 主控 Makefile
# 各平台建置規則拆分為：LINUX.mk / CROSS-WIN64.mk / WIN64.mk / ANDROID.mk / PROVIDER.mk
# ==========================================
ifeq ($(OS),Windows_NT)
    HOST_OS      = Windows
    DEFAULT_GOAL = win64-native-all
    PYTHON       = py
    TREE_CMD     = tree . /f > tree.txt
else
    HOST_OS      = Linux
    DEFAULT_GOAL = all
    PYTHON       = python3
    TREE_CMD     = tree -a > tree.txt
endif

.DEFAULT_GOAL := $(DEFAULT_GOAL)

VERSION        = 0.1.5
ROOT_BUILD_DIR = build
ASSETS_DIR     = assets
DEPS           =

# ==========================================
# 原始碼分類 (嚴格依據目錄結構分流，1:1 對齊 include/)
# ==========================================
# 1. 三端共用核心 (Common - 零網路、零音訊、零視窗依賴)
COMMON_SRC = \
	src/Core/CoreContext.cpp \
	src/System/ThreadPool.cpp \
	src/System/LoggerSystem.cpp \
	src/System/ConsoleSystem.cpp \
	src/System/FileSystem.cpp \
	src/Scene/Scene.cpp \
	src/Scene/SceneManager.cpp \
	src/World/Transform.cpp \
	src/World/EchoSpirit.cpp \
	src/World/Camera3D.cpp \
	src/Resource/GpkArchive.cpp \
	src/Girigara.cpp \
	src/Core/GirigaraLoopStates.cpp \
	src/main.cpp

# 2. 網路模組 (Net - 供 Client 用，Tool 不編譯)
NET_SRC = \
	src/Network/ENetNode.cpp \
	src/Network/NatTraversal.cpp \
	src/Network/NetworkProtocol.cpp \
	src/Network/NetworkSystem.cpp

# 3. 圖形與介面共用層 (GUI Common - 供 Client 用，Server 不編譯)
GUI_COMMON_SRC = \
	src/Renderer/VulkanContext.cpp \
	src/Renderer/VulkanRenderTarget.cpp \
	src/UI/UIViewport.cpp \
	src/Scene/EngineScene.cpp \
	src/Window/WindowManager.cpp \
	src/Window/AndroidWindow.cpp \
	src/Platform/AndroidBridge.cpp \
	src/Platform/ApkSignatureInspector.cpp \
	src/Renderer/VulkanTexture.cpp \
	src/System/KeyboardSystem.cpp \
	src/Font/FontLoader.cpp \
	src/System/SettingsRegistry.cpp \
	src/Resource/FontResource.cpp \
	src/Resource/ImageResource.cpp \
	src/ThirdParty/stb_image_impl.cpp \
	src/Renderer/QuadMesh.cpp \
	src/Renderer/UIRenderer.cpp \
	src/Renderer/WorldRenderer.cpp \
	src/UI/UIElement.cpp \
	src/UI/UIContainer.cpp \
	src/UI/UIPanel.cpp \
	src/UI/UIButton.cpp \
	src/UI/UIToggleBase.cpp \
	src/UI/UICheckbox.cpp \
	src/UI/UIToggleSwitch.cpp \
	src/UI/UIText.cpp \
	src/UI/UIInputField.cpp \
	src/UI/UIWindow.cpp \
	src/UI/UIHorizontalLayout.cpp \
	src/UI/UIVerticalLayout.cpp \
	src/UI/UISlantedLayout.cpp \
	src/UI/UIManager.cpp \
	src/UI/UIFactory.cpp

# 4. 客戶端專屬 (Client - 遊戲場景、音訊系統、全域設定表)
CLIENT_SRC = \
	$(GUI_COMMON_SRC) \
	src/Client/ClientResourceManager.cpp \
	src/Scene/MainMenuScene.cpp \
	src/Scene/GameScene.cpp \
	src/Audio/AudioSystem.cpp \
	src/Resource/AudioResource.cpp \
	src/ThirdParty/miniaudio_impl.cpp \
	src/UI/UISettingsMenu.cpp \
	src/UI/UIConsole.cpp

# 5. 伺服器專屬 (Server - 無頭伺服器與外部設定檔)
SERVER_SRC = \
	src/Server/ServerResourceManager.cpp \
	src/Server/ServerConfig.cpp

# 著色器 SPIR-V 編譯規則（確保執行前已產生最新 .spv）
SPV_SHADERS = assets/shaders/ui.vert.spv assets/shaders/ui.frag.spv assets/shaders/console_bg.frag.spv assets/shaders/world3d.vert.spv assets/shaders/world3d.frag.spv assets/shaders/sprite2d.vert.spv assets/shaders/sprite2d.frag.spv

%.spv: %
	glslc $< -o $@

# 組合目標原始碼
ALL_CLIENT_SRC      = $(COMMON_SRC) $(NET_SRC) $(CLIENT_SRC) $(SERVER_SRC)
ALL_PURE_CLIENT_SRC = $(COMMON_SRC) $(NET_SRC) $(CLIENT_SRC)
ALL_SERVER_SRC      = $(COMMON_SRC) $(NET_SRC) $(SERVER_SRC)
ALL_ENGINE_SRC      = src/engine_main.cpp $(filter-out src/main.cpp, $(ALL_CLIENT_SRC))

# 動態庫原始碼（移除 main.cpp，純 C++23 匯出）
LIB_FANCHFE_SRC     = $(filter-out src/main.cpp, $(ALL_CLIENT_SRC))
LIB_AKIRA_SRC       = $(filter-out src/main.cpp, $(ALL_PURE_CLIENT_SRC))
LIB_NORYK_SRC       = $(filter-out src/main.cpp, $(ALL_SERVER_SRC))

# ==========================================
# 引入各平台子 Makefile
# ==========================================
include LINUX.mk
include CROSS-WIN64.mk
include WIN64.mk
include ANDROID.mk
include PROVIDER.mk

# ==========================================
# 總匯編譯入口與子專案連動
# ==========================================
all:
	$(MAKE) linux-all
	$(MAKE) win64-all
	$(MAKE) android-libs
	$(MAKE) android-provider-apk
	$(MAKE) gomoku-all
	$(MAKE) tool-chine-all

gomoku-all:
	$(MAKE) -C Gomoku all

tool-chine-all:
	@for mk in tool-chine/*/Makefile; do \
		dir=$$(dirname "$$mk"); \
		name=$$(basename "$$dir"); \
		$(MAKE) -C "$$dir" BUILD_DIR="$(CURDIR)/$(ROOT_BUILD_DIR)/tool-chine/$$name" all || exit 1; \
	done

tool-michelle-all:
ifeq ($(HOST_OS),Windows)
	$(MAKE) -C tool-chine/Girigara-Inmon-Shadow-Michelle BUILD_DIR="$(CURDIR)/$(ROOT_BUILD_DIR)/tool-chine/Girigara-Inmon-Shadow-Michelle" win64-all
else
	$(MAKE) -C tool-chine/Girigara-Inmon-Shadow-Michelle BUILD_DIR="$(CURDIR)/$(ROOT_BUILD_DIR)/tool-chine/Girigara-Inmon-Shadow-Michelle" linux-all
endif

# ==========================================
# 清理與輔助工具 (跨平台相容)
# ==========================================
clean:
ifeq ($(HOST_OS),Windows)
	@echo 清理建置輸出目錄 (Windows)...
	@if exist $(ROOT_BUILD_DIR) rmdir /S /Q $(ROOT_BUILD_DIR)
else
	@echo "清理建置輸出目錄 (Linux)..."
	rm -rf $(ROOT_BUILD_DIR) $(FLATPAK_BUILD_DIR) $(FLATPAK_REPO)
endif

-include $(DEPS)

tree:
	$(TREE_CMD)

map:
	$(PYTHON) genProjectMap.py

# ==========================================
# 說明文件 (跨平台 Linux / Windows CMD 相容)
# ==========================================
help:
	@printf '%s\n' \
	"============================================================================" \
	"  Project Girigara - Makefile 編譯與打包指令總覽 (目前環境: $(HOST_OS))" \
	"============================================================================" \
	"  [預設與全量編譯]" \
	"    make                     - 執行預設目標 ($(DEFAULT_GOAL))" \
	"    make all                 - 建置 Linux / Win64 / AndroidSo / Provider APK / Gomoku / Michelle" \
	"    make linux-all           - 建置 Linux 原生全端 (LINUX.mk)" \
	"    make win64-all           - 建置 Windows 交叉編譯全端 (CROSS-WIN64.mk)" \
	"    make win64-native-all    - 建置 Windows 原生全端 (WIN64.mk)" \
	"    make android-libs        - 建置 Android .so 至 build/AndroidSo/arm64-v8a/ (ANDROID.mk)" \
	"    make android-provider-apk - 建置純動態庫提供者 APK (PROVIDER.mk)" \
	"    make gomoku-all          - 呼叫 Gomoku/Makefile make all" \
	"    make tool-michelle-all   - 呼叫 tool-chine/Girigara-Inmon-Shadow-Michelle/Makefile make all" \
	"" \
	"  [開發輔助與清理]" \
	"    make map / tree / clean" \
	"============================================================================"

.PHONY: all gomoku-all tool-chine-all tool-michelle-all clean tree map help
