package com.hahenru.girigara;

import android.content.Context;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageManager;
import android.util.Log;

import java.io.BufferedReader;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.HashMap;
import java.util.Map;

/**
 * 負責讀取 assets/girigara_android.cfg 並執行原生函式庫 (.so) 載入策略。
 */
final class GirigaraBridgeConfig {

    private static final String TAG = "GirigaraBridge";
    private static final String CONFIG_ASSET_PATH = "girigara_android.cfg";

    String appMode = "game";
    String soLoadPolicy = "play_standard";
    String providerPackage = "com.hahenru.enging.girigara.v1.official.provider";
    String engineLib = "fanchfe";
    String gameLib = "";
    String providerVersionText = "Project Girigara Engine";

    static GirigaraBridgeConfig load(Context context) {
        GirigaraBridgeConfig cfg = new GirigaraBridgeConfig();
        Map<String, String> kv = new HashMap<>();
        try (InputStream is = context.getAssets().open(CONFIG_ASSET_PATH);
             BufferedReader br = new BufferedReader(new InputStreamReader(is, StandardCharsets.UTF_8))) {
            String line;
            while ((line = br.readLine()) != null) {
                String trimmed = line.trim();
                if (trimmed.isEmpty() || trimmed.startsWith("#") || trimmed.startsWith(";")) {
                    continue;
                }
                int eq = trimmed.indexOf('=');
                if (eq <= 0) {
                    continue;
                }
                kv.put(trimmed.substring(0, eq).trim(), trimmed.substring(eq + 1).trim());
            }
        } catch (IOException e) {
            Log.w(TAG, "未找到 " + CONFIG_ASSET_PATH + "，使用預設設定: " + e.getMessage());
        }

        if (kv.containsKey("app_mode"))              cfg.appMode             = kv.get("app_mode");
        if (kv.containsKey("so_load_policy"))        cfg.soLoadPolicy        = kv.get("so_load_policy");
        if (kv.containsKey("provider_package"))      cfg.providerPackage     = kv.get("provider_package");
        if (kv.containsKey("engine_lib"))            cfg.engineLib           = kv.get("engine_lib");
        if (kv.containsKey("game_lib"))              cfg.gameLib             = kv.get("game_lib");
        if (kv.containsKey("provider_version_text")) cfg.providerVersionText = kv.get("provider_version_text");
        return cfg;
    }

    String loadNativeLibraries(Context context) {
        try {
            boolean engineLoaded = false;

            if ("sideload_provider_first".equalsIgnoreCase(soLoadPolicy)) {
                engineLoaded = tryLoadFromProvider(context, providerPackage, engineLib);
            }

            if (!engineLoaded) {
                tryLoadLibraryOptional("c++_shared");
                if (engineLib != null && !engineLib.isEmpty()) {
                    System.loadLibrary(engineLib);
                }
            }

            if (gameLib != null && !gameLib.isEmpty()) {
                System.loadLibrary(gameLib);
            }
            return null;
        } catch (UnsatisfiedLinkError | SecurityException e) {
            Log.e(TAG, "原生函式庫載入失敗", e);
            return "無法載入必要的原生函式庫 (" + engineLib + " / " + gameLib + ")。\n"
                    + "策略: " + soLoadPolicy + "\n"
                    + "錯誤: " + e.getMessage();
        }
    }

    private static void tryLoadLibraryOptional(String libName) {
        try {
            System.loadLibrary(libName);
        } catch (UnsatisfiedLinkError ignored) {
            // 若目標建置未獨立附帶 libc++_shared.so 則忽略
        }
    }

    /**
     * 側載專用：嘗試從 Provider APK 的 nativeLibraryDir 載入 libc++_shared.so 與引擎 .so。
     */
    private static boolean tryLoadFromProvider(Context context, String providerPackage, String engineLib) {
        if (providerPackage == null || providerPackage.isEmpty()
                || engineLib == null || engineLib.isEmpty()) {
            return false;
        }
        try {
            ApplicationInfo info = context.getPackageManager().getApplicationInfo(
                    providerPackage, PackageManager.ApplicationInfoFlags.of(0));
            if (info == null || info.nativeLibraryDir == null) {
                return false;
            }
            File dir = new File(info.nativeLibraryDir);
            File libCpp = new File(dir, "libc++_shared.so");
            File libEngine = new File(dir, "lib" + engineLib + ".so");
            if (!libEngine.isFile()) {
                return false;
            }
            if (libCpp.isFile()) {
                System.load(libCpp.getAbsolutePath());
            }
            System.load(libEngine.getAbsolutePath());
            Log.i(TAG, "已從 Provider 載入引擎庫: " + libEngine.getAbsolutePath());
            return true;
        } catch (PackageManager.NameNotFoundException e) {
            Log.i(TAG, "未安裝 Provider (" + providerPackage + ")，回退至 APK 內建函式庫");
            return false;
        } catch (UnsatisfiedLinkError | SecurityException e) {
            Log.w(TAG, "從 Provider 載入失敗，回退至 APK 內建函式庫: " + e.getMessage());
            return false;
        }
    }
}
