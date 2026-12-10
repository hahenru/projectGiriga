package com.hahenru.girigara;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.AlertDialog;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.DialogInterface;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageManager;
import android.content.res.AssetManager;
import android.graphics.Color;
import android.graphics.Insets;
import android.hardware.input.InputManager;
import android.net.Uri;
import android.net.wifi.WifiManager;
import android.os.BatteryManager;
import android.os.Build;
import android.os.Bundle;
import android.os.PowerManager;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.os.VibratorManager;
import android.text.InputType;
import android.util.DisplayMetrics;
import android.util.Log;
import android.util.TypedValue;
import android.view.Display;
import android.view.Gravity;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.view.inputmethod.InputMethodManager;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;
import android.window.BackEvent;
import android.window.OnBackAnimationCallback;
import android.window.OnBackInvokedCallback;
import android.window.OnBackInvokedDispatcher;

import java.io.BufferedReader;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.HashMap;
import java.util.Locale;
import java.util.Map;

/**
 * Project Girigara 統一 Android 橋接器（純 android.app.Activity + SurfaceView）。
 *
 * 完整架構、assets/girigara_android.cfg 規格、Google Play / 側載雙 Manifest 策略、
 * 以及預留擴充指令表（執行期權限、SAF 系統檔案選擇器等）請參閱：
 *   Specifications/platform/android/AndroidBridgeSpec.md
 *
 * 最低支援 Android 13 (API 33)，目標 Android 16 (API 36)，零 AndroidX / 零 Gradle 依賴。
 */
public class GirigaraActivity extends Activity
        implements SurfaceHolder.Callback2,
                   InputManager.InputDeviceListener,
                   PowerManager.OnThermalStatusChangedListener {

    private static final String TAG = "GirigaraBridge";
    private static final String CONFIG_ASSET_PATH = "girigara_android.cfg";

    // 返回手勢 / 預測返回階段常數（對應 AndroidBridgeSpec.md §3.1）
    public static final int BACK_PHASE_STARTED    = 0;
    public static final int BACK_PHASE_PROGRESSED = 1;
    public static final int BACK_PHASE_CANCELLED  = 2;
    public static final int BACK_PHASE_INVOKED    = 3;

    // =========================================================================
    // 預留擴充指令常數表（詳細規格見 Specifications/platform/android/AndroidBridgeSpec.md §4）
    // =========================================================================
    public static final int EXT_CMD_REQUEST_PERMISSION  = 1001;
    public static final int EXT_CMD_CHECK_PERMISSION    = 1002;
    public static final int EXT_CMD_SAF_OPEN_DOCUMENT   = 2001;
    public static final int EXT_CMD_SAF_CREATE_DOCUMENT = 2002;
    public static final int EXT_CMD_SAF_OPEN_TREE       = 2003;

    public static final int EXT_STATUS_OK              = 0;
    public static final int EXT_STATUS_CANCELLED       = -1;
    public static final int EXT_STATUS_NOT_IMPLEMENTED = -2;
    public static final int EXT_STATUS_ERROR           = -3;

    // =========================================================================
    // 設定檔狀態（由 assets/girigara_android.cfg 讀取）
    // =========================================================================
    private String mAppMode             = "game";
    private String mSoLoadPolicy        = "play_standard";
    private String mProviderPackage     = "com.hahenru.enging.girigara.v1.official.provider";
    private String mEngineLib           = "fanchfe";
    private String mGameLib             = "";
    private String mProviderVersionText = "Project Girigara Engine";

    // =========================================================================
    // 執行期系統元件
    // =========================================================================
    private boolean mNativeReady = false;
    private boolean mImmersiveEnabled = true;
    private SurfaceView mSurfaceView = null;
    private InputManager mInputManager = null;
    private PowerManager mPowerManager = null;
    private WifiManager.MulticastLock mMulticastLock = null;
    private OnBackInvokedCallback mBackInvokedCallback = null;
    private boolean mBackInterceptRegistered = false;
    private Toast mActiveToast = null;

    // =========================================================================
    // JNI 原生回調（全採基本型別 Push 模式，避免高頻配置與反射輪詢）
    // C++ 端透過 JNI_OnLoad + RegisterNatives 綁定至 com/hahenru/girigara/GirigaraActivity
    // =========================================================================
    private native void nativeOnCreate(AssetManager assetManager, String internalDataPath, String cachePath);
    private native void nativeOnStart();
    private native void nativeOnResume();
    private native void nativeOnPause();
    private native void nativeOnStop();
    private native void nativeOnDestroy();
    private native void nativeOnWindowFocusChanged(boolean hasFocus);
    private native void nativeOnSurfaceCreated(Surface surface, int width, int height);
    private native void nativeOnSurfaceChanged(Surface surface, int width, int height);
    private native void nativeOnSurfaceDestroyed();
    private native void nativeOnSafeAreaInsetsChanged(int left, int top, int right, int bottom);

    // 多實體輸入（Multi-Seat）：全附帶 deviceId
    private native void nativeOnTouchEvent(int deviceId, int pointerId, int action, float x, float y, float pressure);
    private native void nativeOnMouseEvent(int deviceId, int action, int buttonState, float x, float y, float scrollX, float scrollY, boolean relative);
    private native void nativeOnKeyEvent(int deviceId, int keyCode, int action, int metaState, int repeatCount, int unicodeChar);
    private native void nativeOnGamepadAxis(int deviceId, float lx, float ly, float rx, float ry, float lt, float rt, float hatX, float hatY);
    private native void nativeOnInputDeviceChanged(int deviceId, int changeType, int sources, String name);

    // 系統事件推播（Push，取代每幀輪詢）
    private native void nativeOnBackGesture(int phase, float progress, int swipeEdge, float touchX, float touchY);
    private native void nativeOnDeepLink(String url);
    private native void nativeOnTextInputResult(boolean committed, String text);
    private native void nativeOnThermalStatusChanged(int thermalStatus);
    private native void nativeOnExtensionResult(int cmdId, int requestId, int statusCode, String payload);

    // =========================================================================
    // Activity 生命週期
    // =========================================================================
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        loadBridgeConfig();

        if ("provider".equalsIgnoreCase(mAppMode)) {
            mImmersiveEnabled = false;
            setupProviderUi();
            return;
        }

        String loadError = loadNativeLibraries();
        if (loadError != null) {
            mImmersiveEnabled = false;
            showFatalLibraryErrorUi(loadError);
            return;
        }

        mNativeReady = true;

        mInputManager = (InputManager) getSystemService(Context.INPUT_SERVICE);
        if (mInputManager != null) {
            mInputManager.registerInputDeviceListener(this, null);
        }

        mPowerManager = (PowerManager) getSystemService(Context.POWER_SERVICE);
        if (mPowerManager != null) {
            mPowerManager.addThermalStatusListener(this);
        }

        registerPredictiveBackCallback();

        setupGameSurfaceView();
        enterImmersiveMode();

        String internalPath = getFilesDir() != null ? getFilesDir().getAbsolutePath() : "";
        String cachePath = getCacheDir() != null ? getCacheDir().getAbsolutePath() : "";
        nativeOnCreate(getAssets(), internalPath, cachePath);

        dispatchIntentUrl(getIntent());
    }

    @Override
    protected void onStart() {
        super.onStart();
        if (mNativeReady) {
            nativeOnStart();
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (mImmersiveEnabled) {
            enterImmersiveMode();
        }
        if (mNativeReady) {
            nativeOnResume();
        }
    }

    @Override
    protected void onPause() {
        if (mNativeReady) {
            nativeOnPause();
        }
        super.onPause();
    }

    @Override
    protected void onStop() {
        if (mNativeReady) {
            nativeOnStop();
        }
        super.onStop();
    }

    @Override
    protected void onDestroy() {
        cancelActiveToast();
        unregisterPredictiveBackCallback();
        setMulticastLockEnabled(false);

        if (mInputManager != null) {
            mInputManager.unregisterInputDeviceListener(this);
            mInputManager = null;
        }
        if (mPowerManager != null) {
            mPowerManager.removeThermalStatusListener(this);
            mPowerManager = null;
        }
        if (mNativeReady) {
            nativeOnDestroy();
            mNativeReady = false;
        }
        super.onDestroy();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus && mImmersiveEnabled) {
            enterImmersiveMode();
        }
        if (mNativeReady) {
            nativeOnWindowFocusChanged(hasFocus);
        }
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        dispatchIntentUrl(intent);
    }

    // =========================================================================
    // 設定檔讀取與 .so 載入策略（Play 標準 / 側載 Provider 優先回退）
    // =========================================================================
    private void loadBridgeConfig() {
        Map<String, String> kv = new HashMap<>();
        try (InputStream is = getAssets().open(CONFIG_ASSET_PATH);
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
                String key = trimmed.substring(0, eq).trim();
                String val = trimmed.substring(eq + 1).trim();
                kv.put(key, val);
            }
        } catch (IOException e) {
            Log.w(TAG, "未找到 " + CONFIG_ASSET_PATH + "，使用預設設定: " + e.getMessage());
        }

        if (kv.containsKey("app_mode"))             mAppMode             = kv.get("app_mode");
        if (kv.containsKey("so_load_policy"))       mSoLoadPolicy        = kv.get("so_load_policy");
        if (kv.containsKey("provider_package"))     mProviderPackage     = kv.get("provider_package");
        if (kv.containsKey("engine_lib"))           mEngineLib           = kv.get("engine_lib");
        if (kv.containsKey("game_lib"))             mGameLib             = kv.get("game_lib");
        if (kv.containsKey("provider_version_text")) mProviderVersionText = kv.get("provider_version_text");
    }

    private String loadNativeLibraries() {
        try {
            boolean engineLoaded = false;

            if ("sideload_provider_first".equalsIgnoreCase(mSoLoadPolicy)) {
                engineLoaded = tryLoadFromProvider(mProviderPackage, mEngineLib);
            }

            if (!engineLoaded) {
                // 標準載入順序：先 c++_shared -> 引擎庫 -> 遊戲庫
                tryLoadLibraryOptional("c++_shared");
                if (mEngineLib != null && !mEngineLib.isEmpty()) {
                    System.loadLibrary(mEngineLib);
                }
            }

            if (mGameLib != null && !mGameLib.isEmpty()) {
                System.loadLibrary(mGameLib);
            }
            return null;
        } catch (UnsatisfiedLinkError | SecurityException e) {
            Log.e(TAG, "原生函式庫載入失敗", e);
            return "無法載入必要的原生函式庫 (" + mEngineLib + " / " + mGameLib + ")。\n"
                    + "策略: " + mSoLoadPolicy + "\n"
                    + "錯誤: " + e.getMessage();
        }
    }

    private void tryLoadLibraryOptional(String libName) {
        try {
            System.loadLibrary(libName);
        } catch (UnsatisfiedLinkError ignored) {
            // 若目標建置未獨立附帶 libc++_shared.so 則忽略
        }
    }

    /**
     * 側載專用：嘗試從 Provider APK 的 nativeLibraryDir 載入 libc++_shared.so 與引擎 .so。
     * 注意：此方法刻意隔離為單一私有函式，若未來 Google Play 靜態審查對此段字節碼敏感，
     * 可於建置期替換為直接回傳 false 的空殼而不影響其餘橋接邏輯。
     */
    private boolean tryLoadFromProvider(String providerPackage, String engineLib) {
        if (providerPackage == null || providerPackage.isEmpty()
                || engineLib == null || engineLib.isEmpty()) {
            return false;
        }
        try {
            ApplicationInfo info = getPackageManager().getApplicationInfo(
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

    // =========================================================================
    // 畫面建置（遊戲 SurfaceView / Provider 資訊頁 / 缺庫錯誤頁）
    // =========================================================================
    private void setupGameSurfaceView() {
        mSurfaceView = new SurfaceView(this);
        mSurfaceView.setFocusable(true);
        mSurfaceView.setFocusableInTouchMode(true);
        mSurfaceView.getHolder().addCallback(this);

        // 外接滑鼠指標鎖定（FPS / 編輯器）
        mSurfaceView.setOnCapturedPointerListener(new View.OnCapturedPointerListener() {
            @Override
            public boolean onCapturedPointer(View view, MotionEvent event) {
                return forwardMouseEvent(event, true);
            }
        });

        // 監聽劉海 / 挖孔 / 系統列安全區邊距
        mSurfaceView.setOnApplyWindowInsetsListener(new View.OnApplyWindowInsetsListener() {
            @Override
            public WindowInsets onApplyWindowInsets(View v, WindowInsets insets) {
                if (mNativeReady) {
                    Insets safe = insets.getInsets(
                            WindowInsets.Type.displayCutout() | WindowInsets.Type.systemBars());
                    nativeOnSafeAreaInsetsChanged(safe.left, safe.top, safe.right, safe.bottom);
                }
                return insets;
            }
        });

        setContentView(mSurfaceView);
        mSurfaceView.requestFocus();
    }

    private void setupProviderUi() {
        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(Color.WHITE);

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setGravity(Gravity.CENTER_HORIZONTAL);
        int pad = dpToPx(24);
        root.setPadding(pad, dpToPx(48), pad, pad);

        TextView titleView = new TextView(this);
        titleView.setText(mProviderVersionText);
        titleView.setTextColor(Color.BLACK);
        titleView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
        titleView.setGravity(Gravity.CENTER);
        root.addView(titleView);

        TextView statusView = new TextView(this);
        statusView.setText(collectDeviceStatusReport());
        statusView.setTextColor(Color.DKGRAY);
        statusView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        statusView.setPadding(0, dpToPx(20), 0, dpToPx(20));
        root.addView(statusView);

        Button shareBtn = new Button(this);
        shareBtn.setText("匯出 / 分享裝置狀態報告");
        shareBtn.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                shareDeviceStatusReport();
            }
        });
        root.addView(shareBtn);

        scroll.addView(root);
        setContentView(scroll);
    }

    private void showFatalLibraryErrorUi(final String errorMessage) {
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setGravity(Gravity.CENTER);
        root.setBackgroundColor(Color.rgb(24, 26, 32));
        int pad = dpToPx(24);
        root.setPadding(pad, pad, pad, pad);

        TextView tv = new TextView(this);
        tv.setText(errorMessage);
        tv.setTextColor(Color.WHITE);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        root.addView(tv);

        Button shareBtn = new Button(this);
        shareBtn.setText("分享診斷與裝置資訊");
        shareBtn.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                shareText("Girigara 啟動診斷", errorMessage + "\n\n" + collectDeviceStatusReport());
            }
        });
        root.addView(shareBtn);

        setContentView(root);
    }

    private int dpToPx(int dp) {
        return Math.round(TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, dp, getResources().getDisplayMetrics()));
    }

    // =========================================================================
    // SurfaceHolder.Callback2
    // =========================================================================
    @Override
    public void surfaceCreated(SurfaceHolder holder) {
        if (!mNativeReady) return;
        Surface surface = holder.getSurface();
        int w = holder.getSurfaceFrame() != null ? holder.getSurfaceFrame().width() : 0;
        int h = holder.getSurfaceFrame() != null ? holder.getSurfaceFrame().height() : 0;
        nativeOnSurfaceCreated(surface, w, h);
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        if (!mNativeReady) return;
        nativeOnSurfaceChanged(holder.getSurface(), width, height);
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        if (!mNativeReady) return;
        nativeOnSurfaceDestroyed();
    }

    @Override
    public void surfaceRedrawNeeded(SurfaceHolder holder) {
        // 由 C++ 引擎主迴圈自主管理渲染節奏
    }

    // =========================================================================
    // 輸入事件轉發（多點觸控 / 滑鼠 / 鍵盤 / 手把，全帶 deviceId，零物件配置）
    // =========================================================================
    @Override
    public boolean onTouchEvent(MotionEvent event) {
        if (!mNativeReady) return super.onTouchEvent(event);

        int source = event.getSource();
        if ((source & InputDevice.SOURCE_MOUSE) == InputDevice.SOURCE_MOUSE) {
            return forwardMouseEvent(event, false);
        }

        int deviceId = event.getDeviceId();
        int actionMasked = event.getActionMasked();
        if (actionMasked == MotionEvent.ACTION_MOVE) {
            int count = event.getPointerCount();
            for (int i = 0; i < count; ++i) {
                nativeOnTouchEvent(
                        deviceId,
                        event.getPointerId(i),
                        actionMasked,
                        event.getX(i),
                        event.getY(i),
                        event.getPressure(i));
            }
        } else {
            int idx = event.getActionIndex();
            nativeOnTouchEvent(
                    deviceId,
                    event.getPointerId(idx),
                    actionMasked,
                    event.getX(idx),
                    event.getY(idx),
                    event.getPressure(idx));
        }
        return true;
    }

    @Override
    public boolean onGenericMotionEvent(MotionEvent event) {
        if (!mNativeReady) return super.onGenericMotionEvent(event);

        int source = event.getSource();
        if ((source & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK
                && event.getAction() == MotionEvent.ACTION_MOVE) {
            nativeOnGamepadAxis(
                    event.getDeviceId(),
                    event.getAxisValue(MotionEvent.AXIS_X),
                    event.getAxisValue(MotionEvent.AXIS_Y),
                    event.getAxisValue(MotionEvent.AXIS_Z),
                    event.getAxisValue(MotionEvent.AXIS_RZ),
                    event.getAxisValue(MotionEvent.AXIS_LTRIGGER),
                    event.getAxisValue(MotionEvent.AXIS_RTRIGGER),
                    event.getAxisValue(MotionEvent.AXIS_HAT_X),
                    event.getAxisValue(MotionEvent.AXIS_HAT_Y));
            return true;
        }

        if ((source & InputDevice.SOURCE_MOUSE) == InputDevice.SOURCE_MOUSE) {
            return forwardMouseEvent(event, false);
        }

        return super.onGenericMotionEvent(event);
    }

    private boolean forwardMouseEvent(MotionEvent event, boolean relative) {
        if (!mNativeReady) return false;
        nativeOnMouseEvent(
                event.getDeviceId(),
                event.getActionMasked(),
                event.getButtonState(),
                event.getX(),
                event.getY(),
                event.getAxisValue(MotionEvent.AXIS_HSCROLL),
                event.getAxisValue(MotionEvent.AXIS_VSCROLL),
                relative);
        return true;
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        if (!mNativeReady) return super.dispatchKeyEvent(event);

        int keyCode = event.getKeyCode();
        // 音量鍵交還系統處理
        if (keyCode == KeyEvent.KEYCODE_VOLUME_UP
                || keyCode == KeyEvent.KEYCODE_VOLUME_DOWN
                || keyCode == KeyEvent.KEYCODE_VOLUME_MUTE) {
            return super.dispatchKeyEvent(event);
        }

        // 返回鍵（實體鍵盤 / 傳統三鍵導覽 / 手把 B 鍵映射）：
        // 若系統已啟用 OnBackInvokedDispatcher，交由系統轉成統一的 BackGesture，避免重複觸發；
        // 若未攔截則於 ACTION_UP 統一送出 BACK_PHASE_INVOKED。
        if (keyCode == KeyEvent.KEYCODE_BACK) {
            if (isFinishing() || isDestroyed()) {
                return true;
            }
            if (mBackInterceptRegistered) {
                return super.dispatchKeyEvent(event);
            }
            if (event.getAction() == KeyEvent.ACTION_UP && !event.isCanceled()) {
                nativeOnBackGesture(BACK_PHASE_INVOKED, 1.0f, 0, 0.0f, 0.0f);
            }
            return true;
        }

        nativeOnKeyEvent(
                event.getDeviceId(),
                keyCode,
                event.getAction(),
                event.getMetaState(),
                event.getRepeatCount(),
                event.getUnicodeChar());
        return true;
    }

    // InputManager.InputDeviceListener（手把 / 外接鍵鼠熱插拔通知）
    @Override
    public void onInputDeviceAdded(int deviceId) {
        notifyInputDeviceChange(deviceId, 1);
    }

    @Override
    public void onInputDeviceRemoved(int deviceId) {
        notifyInputDeviceChange(deviceId, 2);
    }

    @Override
    public void onInputDeviceChanged(int deviceId) {
        notifyInputDeviceChange(deviceId, 3);
    }

    private void notifyInputDeviceChange(int deviceId, int changeType) {
        if (!mNativeReady) return;
        InputDevice dev = InputDevice.getDevice(deviceId);
        int sources = dev != null ? dev.getSources() : 0;
        String name = dev != null && dev.getName() != null ? dev.getName() : "";
        nativeOnInputDeviceChanged(deviceId, changeType, sources, name);
    }

    // PowerManager.OnThermalStatusChangedListener（過熱降頻通知）
    @Override
    public void onThermalStatusChanged(int status) {
        if (mNativeReady) {
            nativeOnThermalStatusChanged(status);
        }
    }

    private void dispatchIntentUrl(Intent intent) {
        if (!mNativeReady || intent == null) return;
        Uri data = intent.getData();
        if (data != null) {
            nativeOnDeepLink(data.toString());
        }
    }

    // =========================================================================
    // Android 13~16 系統返回與預測返回（Predictive Back）攔截
    // API 34+ 使用 OnBackAnimationCallback 推播即時滑動進度；API 33 使用 OnBackInvokedCallback
    // =========================================================================
    private void registerPredictiveBackCallback() {
        if (mBackInterceptRegistered) return;
        if (mBackInvokedCallback == null) {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE) {
                mBackInvokedCallback = new OnBackAnimationCallback() {
                    @Override
                    public void onBackStarted(BackEvent backEvent) {
                        if (mNativeReady) {
                            nativeOnBackGesture(
                                    BACK_PHASE_STARTED,
                                    backEvent.getProgress(),
                                    backEvent.getSwipeEdge(),
                                    backEvent.getTouchX(),
                                    backEvent.getTouchY());
                        }
                    }

                    @Override
                    public void onBackProgressed(BackEvent backEvent) {
                        if (mNativeReady) {
                            nativeOnBackGesture(
                                    BACK_PHASE_PROGRESSED,
                                    backEvent.getProgress(),
                                    backEvent.getSwipeEdge(),
                                    backEvent.getTouchX(),
                                    backEvent.getTouchY());
                        }
                    }

                    @Override
                    public void onBackCancelled() {
                        if (mNativeReady) {
                            nativeOnBackGesture(BACK_PHASE_CANCELLED, 0.0f, 0, 0.0f, 0.0f);
                        }
                    }

                    @Override
                    public void onBackInvoked() {
                        if (mNativeReady && !isFinishing() && !isDestroyed()) {
                            nativeOnBackGesture(BACK_PHASE_INVOKED, 1.0f, 0, 0.0f, 0.0f);
                        }
                    }
                };
            } else {
                mBackInvokedCallback = new OnBackInvokedCallback() {
                    @Override
                    public void onBackInvoked() {
                        if (mNativeReady && !isFinishing() && !isDestroyed()) {
                            nativeOnBackGesture(BACK_PHASE_INVOKED, 1.0f, 0, 0.0f, 0.0f);
                        }
                    }
                };
            }
        }
        getOnBackInvokedDispatcher().registerOnBackInvokedCallback(
                OnBackInvokedDispatcher.PRIORITY_DEFAULT, mBackInvokedCallback);
        mBackInterceptRegistered = true;
    }

    private void unregisterPredictiveBackCallback() {
        if (!mBackInterceptRegistered || mBackInvokedCallback == null) return;
        getOnBackInvokedDispatcher().unregisterOnBackInvokedCallback(mBackInvokedCallback);
        mBackInterceptRegistered = false;
    }

    /**
     * 控制是否由引擎攔截系統返回事件。
     * 設為 false 時，系統會接管並播放 Android 14~16 原生「縮回桌面」預測返回動畫。
     */
    public void setSystemBackInterceptEnabled(final boolean enabled) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (enabled) {
                    registerPredictiveBackCallback();
                } else {
                    unregisterPredictiveBackCallback();
                }
            }
        });
    }

    /** 將 App 退至背景但不關閉行程（對應最底層策略：返回直接退出 App 但不關閉軟體）。 */
    public void moveTaskToBackground() {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                cancelActiveToast();
                moveTaskToBack(true);
            }
        });
    }

    private void cancelActiveToast() {
        if (mActiveToast != null) {
            mActiveToast.cancel();
            mActiveToast = null;
        }
    }

    /** 顯示短暫系統提示（例如「再按一次返回鍵退出」）。 */
    public void showToast(final String message, final boolean longDuration) {
        if (message == null || message.isEmpty()) return;
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (isFinishing() || isDestroyed()) return;
                cancelActiveToast();
                mActiveToast = Toast.makeText(
                        GirigaraActivity.this,
                        message,
                        longDuration ? Toast.LENGTH_LONG : Toast.LENGTH_SHORT
                );
                mActiveToast.show();
            }
        });
    }

    // =========================================================================
    // C++ 呼叫 Java 的平台能力接口（C++ 端快取 jmethodID 呼叫）
    // =========================================================================

    public void enterImmersiveMode() {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (getWindow() == null) return;
                getWindow().setDecorFitsSystemWindows(false);
                WindowManager.LayoutParams lp = getWindow().getAttributes();
                lp.layoutInDisplayCutoutMode =
                        WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
                getWindow().setAttributes(lp);

                WindowInsetsController controller = getWindow().getInsetsController();
                if (controller != null) {
                    controller.hide(WindowInsets.Type.statusBars() | WindowInsets.Type.navigationBars());
                    controller.setSystemBarsBehavior(
                            WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                }
            }
        });
    }

    public void setKeepScreenOn(final boolean enabled) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (getWindow() == null) return;
                if (enabled) {
                    getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                } else {
                    getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                }
            }
        });
    }

    public void setPreferredRefreshRate(final float fps) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (mSurfaceView == null) return;
                Surface surface = mSurfaceView.getHolder().getSurface();
                if (surface != null && surface.isValid()) {
                    surface.setFrameRate(
                            fps,
                            Surface.FRAME_RATE_COMPATIBILITY_DEFAULT,
                            Surface.CHANGE_FRAME_RATE_ONLY_IF_SEAMLESS);
                }
            }
        });
    }

    public void setPointerCapture(final boolean capture) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (mSurfaceView == null) return;
                if (capture) {
                    mSurfaceView.requestPointerCapture();
                } else {
                    mSurfaceView.releasePointerCapture();
                }
            }
        });
    }

    public void setRequestedOrientationMode(final int orientation) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                setRequestedOrientation(orientation);
            }
        });
    }

    public void finishActivity() {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                cancelActiveToast();
                finish();
            }
        });
    }

    public void copyToClipboard(final String label, final String text) {
        if (text == null) return;
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                ClipboardManager cm = (ClipboardManager) getSystemService(Context.CLIPBOARD_SERVICE);
                if (cm != null) {
                    cm.setPrimaryClip(ClipData.newPlainText(label != null ? label : "Girigara", text));
                }
            }
        });
    }

    public String readFromClipboard() {
        ClipboardManager cm = (ClipboardManager) getSystemService(Context.CLIPBOARD_SERVICE);
        if (cm == null || !cm.hasPrimaryClip()) return "";
        ClipData clip = cm.getPrimaryClip();
        if (clip == null || clip.getItemCount() == 0) return "";
        CharSequence seq = clip.getItemAt(0).coerceToText(this);
        return seq != null ? seq.toString() : "";
    }

    /** 彈出原生「輸入框 + 虛擬鍵盤」對話窗，結果直接 Push 回 nativeOnTextInputResult。 */
    public void showInputDialog(final String title, final String initialText, final boolean numericOnly) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                final EditText edit = new EditText(GirigaraActivity.this);
                edit.setSingleLine(true);
                if (numericOnly) {
                    edit.setInputType(InputType.TYPE_CLASS_NUMBER);
                } else {
                    edit.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI);
                }
                if (initialText != null) {
                    edit.setText(initialText);
                    edit.setSelection(initialText.length());
                }

                AlertDialog.Builder builder = new AlertDialog.Builder(GirigaraActivity.this);
                builder.setTitle(title != null && !title.isEmpty()
                        ? title
                        : (numericOnly ? "輸入數字" : "輸入文字"));
                builder.setView(edit);
                builder.setPositiveButton("確定", new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface dialog, int which) {
                        if (mNativeReady) {
                            nativeOnTextInputResult(true, edit.getText().toString());
                        }
                    }
                });
                builder.setNegativeButton("取消", new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface dialog, int which) {
                        dialog.cancel();
                        if (mNativeReady) {
                            nativeOnTextInputResult(false, "");
                        }
                    }
                });

                AlertDialog dialog = builder.create();
                if (dialog.getWindow() != null) {
                    dialog.getWindow().setSoftInputMode(
                            WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE);
                }
                dialog.setOnDismissListener(new DialogInterface.OnDismissListener() {
                    @Override
                    public void onDismiss(DialogInterface d) {
                        if (mImmersiveEnabled) {
                            enterImmersiveMode();
                        }
                    }
                });
                dialog.show();
                edit.post(new Runnable() {
                    @Override
                    public void run() {
                        edit.requestFocus();
                        InputMethodManager imm = (InputMethodManager) getSystemService(Context.INPUT_METHOD_SERVICE);
                        if (imm != null) {
                            imm.showSoftInput(edit, InputMethodManager.SHOW_IMPLICIT);
                        }
                    }
                });
            }
        });
    }

    /** 區網 UDP 廣播 / 組播探索鎖（需 Manifest 宣告 CHANGE_WIFI_MULTICAST_STATE）。 */
    public void setMulticastLockEnabled(final boolean enabled) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                try {
                    if (enabled) {
                        if (mMulticastLock == null) {
                            WifiManager wm = (WifiManager) getApplicationContext()
                                    .getSystemService(Context.WIFI_SERVICE);
                            if (wm != null) {
                                mMulticastLock = wm.createMulticastLock("GirigaraLanMulticast");
                                mMulticastLock.setReferenceCounted(false);
                            }
                        }
                        if (mMulticastLock != null && !mMulticastLock.isHeld()) {
                            mMulticastLock.acquire();
                        }
                    } else {
                        if (mMulticastLock != null && mMulticastLock.isHeld()) {
                            mMulticastLock.release();
                        }
                    }
                } catch (SecurityException e) {
                    Log.w(TAG, "MulticastLock 切換失敗（缺少權限？）: " + e.getMessage());
                }
            }
        });
    }

    /** 手機馬達震動（amplitude: 1~255，或 VibrationEffect.DEFAULT_AMPLITUDE = -1）。 */
    public void vibratePhone(final long durationMs, final int amplitude) {
        if (durationMs <= 0) return;
        VibratorManager vm = (VibratorManager) getSystemService(Context.VIBRATOR_MANAGER_SERVICE);
        if (vm == null) return;
        Vibrator vibrator = vm.getDefaultVibrator();
        if (vibrator == null || !vibrator.hasVibrator()) return;
        int amp = (amplitude < 1 || amplitude > 255) ? VibrationEffect.DEFAULT_AMPLITUDE : amplitude;
        vibrator.vibrate(VibrationEffect.createOneShot(durationMs, amp));
    }

    /** 指定手把裝置震動（透過 deviceId 對應 InputDevice）。 */
    public void vibrateGamepad(final int deviceId, final long durationMs, final int amplitude) {
        if (durationMs <= 0) return;
        InputDevice dev = InputDevice.getDevice(deviceId);
        if (dev == null) return;
        VibratorManager vm = dev.getVibratorManager();
        if (vm == null) return;
        Vibrator vibrator = vm.getDefaultVibrator();
        if (vibrator == null || !vibrator.hasVibrator()) return;
        int amp = (amplitude < 1 || amplitude > 255) ? VibrationEffect.DEFAULT_AMPLITUDE : amplitude;
        vibrator.vibrate(VibrationEffect.createOneShot(durationMs, amp));
    }

    /** 呼叫系統級分享面板（可用於分享邀請連結、純文字診斷報告等，免掛 FileProvider）。 */
    public void shareText(final String subject, final String text) {
        if (text == null) return;
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                Intent sendIntent = new Intent(Intent.ACTION_SEND);
                sendIntent.setType("text/plain");
                if (subject != null && !subject.isEmpty()) {
                    sendIntent.putExtra(Intent.EXTRA_SUBJECT, subject);
                }
                sendIntent.putExtra(Intent.EXTRA_TEXT, text);
                Intent chooser = Intent.createChooser(sendIntent, subject != null ? subject : "分享");
                startActivity(chooser);
            }
        });
    }

    /** 呼叫使用者預設外部瀏覽器開啟網址（免掛 WebView 依賴）。 */
    public void openBrowser(final String url) {
        if (url == null || url.isEmpty()) return;
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                try {
                    Intent intent = new Intent(Intent.ACTION_VIEW, Uri.parse(url));
                    startActivity(intent);
                } catch (Exception e) {
                    Log.w(TAG, "開啟瀏覽器失敗: " + url + " -> " + e.getMessage());
                }
            }
        });
    }

    /** 收集完整的裝置狀態報告（純文字 key=value），可直接傳給 C++ 或交由 shareText 匯出免 run-as。 */
    public String collectDeviceStatusReport() {
        StringBuilder sb = new StringBuilder(512);
        sb.append("=== Girigara Android Device Report ===\n");
        sb.append("package=").append(getPackageName()).append('\n');
        sb.append("app_mode=").append(mAppMode).append('\n');
        sb.append("so_load_policy=").append(mSoLoadPolicy).append('\n');
        sb.append("manufacturer=").append(Build.MANUFACTURER).append('\n');
        sb.append("model=").append(Build.MODEL).append('\n');
        sb.append("device=").append(Build.DEVICE).append('\n');
        sb.append("android_release=").append(Build.VERSION.RELEASE).append('\n');
        sb.append("sdk_int=").append(Build.VERSION.SDK_INT).append('\n');
        sb.append("supported_abis=").append(Arrays.toString(Build.SUPPORTED_ABIS)).append('\n');
        sb.append("locale=").append(Locale.getDefault().toLanguageTag()).append('\n');

        DisplayMetrics dm = getResources().getDisplayMetrics();
        sb.append("display_px=").append(dm.widthPixels).append('x').append(dm.heightPixels).append('\n');
        sb.append("density_dpi=").append(dm.densityDpi).append('\n');
        Display display = getDisplay();
        if (display != null) {
            sb.append("refresh_rate_hz=").append(display.getRefreshRate()).append('\n');
        }

        ActivityManager am = (ActivityManager) getSystemService(Context.ACTIVITY_SERVICE);
        if (am != null) {
            ActivityManager.MemoryInfo mi = new ActivityManager.MemoryInfo();
            am.getMemoryInfo(mi);
            sb.append("ram_avail_mb=").append(mi.availMem / (1024L * 1024L)).append('\n');
            sb.append("ram_total_mb=").append(mi.totalMem / (1024L * 1024L)).append('\n');
            sb.append("low_memory=").append(mi.lowMemory).append('\n');
        }

        Intent batteryIntent = registerReceiver(null, new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
        if (batteryIntent != null) {
            int level = batteryIntent.getIntExtra(BatteryManager.EXTRA_LEVEL, -1);
            int scale = batteryIntent.getIntExtra(BatteryManager.EXTRA_SCALE, -1);
            int tempTenthC = batteryIntent.getIntExtra(BatteryManager.EXTRA_TEMPERATURE, -1);
            if (level >= 0 && scale > 0) {
                sb.append("battery_percent=").append((level * 100) / scale).append('\n');
            }
            if (tempTenthC >= 0) {
                sb.append("battery_temp_c=").append(tempTenthC / 10.0f).append('\n');
            }
        }

        PowerManager pm = (PowerManager) getSystemService(Context.POWER_SERVICE);
        if (pm != null) {
            sb.append("thermal_status=").append(pm.getCurrentThermalStatus()).append('\n');
        }

        return sb.toString();
    }

    /** 一鍵透過系統分享面板匯出裝置狀態報告（免 adb run-as）。 */
    public void shareDeviceStatusReport() {
        shareText("Girigara 裝置狀態報告 (" + Build.MODEL + ")", collectDeviceStatusReport());
    }

    // =========================================================================
    // 預留擴充指令分派表（Switch Table）
    // 擴充方式與各 cmdId 參數/回傳約定請見：
    //   Specifications/platform/android/AndroidBridgeSpec.md §4
    // =========================================================================
    public void dispatchExtensionCommand(final int cmdId, final int requestId, final String arg1, final String arg2) {
        switch (cmdId) {
            case EXT_CMD_REQUEST_PERMISSION:
            case EXT_CMD_CHECK_PERMISSION:
            case EXT_CMD_SAF_OPEN_DOCUMENT:
            case EXT_CMD_SAF_CREATE_DOCUMENT:
            case EXT_CMD_SAF_OPEN_TREE:
                Log.i(TAG, "擴充指令 cmdId=" + cmdId + " 目前為預留 Stub，實作規格見 Specifications/platform/android/AndroidBridgeSpec.md");
                if (mNativeReady) {
                    nativeOnExtensionResult(cmdId, requestId, EXT_STATUS_NOT_IMPLEMENTED, "not_implemented");
                }
                break;

            default:
                Log.w(TAG, "未知的擴充指令 cmdId=" + cmdId);
                if (mNativeReady) {
                    nativeOnExtensionResult(cmdId, requestId, EXT_STATUS_ERROR, "unknown_cmd");
                }
                break;
        }
    }
}
