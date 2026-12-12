package com.hahenru.girigara;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.res.AssetManager;
import android.graphics.Insets;
import android.hardware.input.InputManager;
import android.net.Uri;
import android.os.Bundle;
import android.os.PowerManager;
import android.util.Log;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowInsets;

/**
 * Project Girigara 統一 Android 橋接器（純 android.app.Activity + SurfaceView）。
 *
 * 模組職責已拆分為同套件輔助類別：
 *   - GirigaraBridgeConfig      : assets/girigara_android.cfg 讀取與 .so 載入策略
 *   - GirigaraBackHandler       : Android 13~16 預測返回攔截與 Toast 管理
 *   - GirigaraInputDispatcher   : 觸控 / 滑鼠 / 鍵盤 / 手把與裝置熱插拔轉發
 *   - GirigaraSystemServices    : 視窗沉浸模式 / 螢幕恆亮 / 剪貼簿 / 輸入框 / 震動 / 分享 / 診斷報告
 *   - GirigaraSignatureInspector: Android 官方 API 簽章憑證讀取
 *
 * 最低支援 Android 13 (API 33)，目標 Android 16 (API 36)，零 AndroidX / 零 Gradle 依賴。
 */
public class GirigaraActivity extends Activity
        implements SurfaceHolder.Callback2,
                   InputManager.InputDeviceListener,
                   PowerManager.OnThermalStatusChangedListener {

    private static final String TAG = "GirigaraBridge";

    // 返回手勢 / 預測返回階段常數（對應 AndroidBridgeSpec.md §3.1）
    public static final int BACK_PHASE_STARTED    = 0;
    public static final int BACK_PHASE_PROGRESSED = 1;
    public static final int BACK_PHASE_CANCELLED  = 2;
    public static final int BACK_PHASE_INVOKED    = 3;

    // 預留擴充指令常數表（詳細規格見 Specifications/platform/android/AndroidBridgeSpec.md §4）
    public static final int EXT_CMD_REQUEST_PERMISSION  = 1001;
    public static final int EXT_CMD_CHECK_PERMISSION    = 1002;
    public static final int EXT_CMD_SAF_OPEN_DOCUMENT   = 2001;
    public static final int EXT_CMD_SAF_CREATE_DOCUMENT = 2002;
    public static final int EXT_CMD_SAF_OPEN_TREE       = 2003;

    public static final int EXT_STATUS_OK              = 0;
    public static final int EXT_STATUS_CANCELLED       = -1;
    public static final int EXT_STATUS_NOT_IMPLEMENTED = -2;
    public static final int EXT_STATUS_ERROR           = -3;

    private GirigaraBridgeConfig mConfig = new GirigaraBridgeConfig();
    private boolean mNativeReady = false;
    private boolean mImmersiveEnabled = true;
    private SurfaceView mSurfaceView = null;
    private InputManager mInputManager = null;
    private PowerManager mPowerManager = null;

    private GirigaraBackHandler mBackHandler = null;
    private GirigaraInputDispatcher mInputDispatcher = null;
    private GirigaraSystemServices mSystemServices = null;

    // =========================================================================
    // JNI 原生回調（由 C++ 端 JNI_OnLoad + RegisterNatives 綁定）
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

    private native void nativeOnTouchEvent(int deviceId, int pointerId, int action, float x, float y, float pressure);
    private native void nativeOnMouseEvent(int deviceId, int action, int buttonState, float x, float y, float scrollX, float scrollY, boolean relative);
    private native void nativeOnKeyEvent(int deviceId, int keyCode, int action, int metaState, int repeatCount, int unicodeChar);
    private native void nativeOnGamepadAxis(int deviceId, float lx, float ly, float rx, float ry, float lt, float rt, float hatX, float hatY);
    private native void nativeOnInputDeviceChanged(int deviceId, int changeType, int sources, String name);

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

        mConfig = GirigaraBridgeConfig.load(this);
        initHelpers();

        if ("provider".equalsIgnoreCase(mConfig.appMode)) {
            mImmersiveEnabled = false;
            mSystemServices.setupProviderUi();
            return;
        }

        String loadError = mConfig.loadNativeLibraries(this);
        if (loadError != null) {
            mImmersiveEnabled = false;
            mSystemServices.showFatalLibraryErrorUi(loadError);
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

        mBackHandler.register();
        setupGameSurfaceView();
        enterImmersiveMode();

        String internalPath = getFilesDir() != null ? getFilesDir().getAbsolutePath() : "";
        String cachePath = getCacheDir() != null ? getCacheDir().getAbsolutePath() : "";
        nativeOnCreate(getAssets(), internalPath, cachePath);

        dispatchIntentUrl(getIntent());
    }

    private void initHelpers() {
        mBackHandler = new GirigaraBackHandler(this, new GirigaraBackHandler.Listener() {
            @Override
            public boolean isNativeReady() {
                return mNativeReady;
            }

            @Override
            public void onBackGesture(int phase, float progress, int swipeEdge, float touchX, float touchY) {
                nativeOnBackGesture(phase, progress, swipeEdge, touchX, touchY);
            }
        });

        mInputDispatcher = new GirigaraInputDispatcher(new GirigaraInputDispatcher.Sink() {
            @Override
            public boolean isNativeReady() {
                return mNativeReady;
            }

            @Override
            public boolean isFinishingOrDestroyed() {
                return isFinishing() || isDestroyed();
            }

            @Override
            public boolean isBackInterceptRegistered() {
                return mBackHandler != null && mBackHandler.isInterceptRegistered();
            }

            @Override
            public void onTouchEvent(int deviceId, int pointerId, int action, float x, float y, float pressure) {
                nativeOnTouchEvent(deviceId, pointerId, action, x, y, pressure);
            }

            @Override
            public void onMouseEvent(int deviceId, int action, int buttonState, float x, float y,
                                     float scrollX, float scrollY, boolean relative) {
                nativeOnMouseEvent(deviceId, action, buttonState, x, y, scrollX, scrollY, relative);
            }

            @Override
            public void onKeyEvent(int deviceId, int keyCode, int action, int metaState, int repeatCount, int unicodeChar) {
                nativeOnKeyEvent(deviceId, keyCode, action, metaState, repeatCount, unicodeChar);
            }

            @Override
            public void onGamepadAxis(int deviceId, float lx, float ly, float rx, float ry,
                                      float lt, float rt, float hatX, float hatY) {
                nativeOnGamepadAxis(deviceId, lx, ly, rx, ry, lt, rt, hatX, hatY);
            }

            @Override
            public void onInputDeviceChanged(int deviceId, int changeType, int sources, String name) {
                nativeOnInputDeviceChanged(deviceId, changeType, sources, name);
            }

            @Override
            public void onBackGesture(int phase, float progress, int swipeEdge, float touchX, float touchY) {
                nativeOnBackGesture(phase, progress, swipeEdge, touchX, touchY);
            }
        });

        mSystemServices = new GirigaraSystemServices(this, new GirigaraSystemServices.Host() {
            @Override
            public boolean isNativeReady() {
                return mNativeReady;
            }

            @Override
            public boolean isImmersiveEnabled() {
                return mImmersiveEnabled;
            }

            @Override
            public SurfaceView getSurfaceView() {
                return mSurfaceView;
            }

            @Override
            public GirigaraBridgeConfig getConfig() {
                return mConfig;
            }

            @Override
            public void onTextInputResult(boolean committed, String text) {
                nativeOnTextInputResult(committed, text);
            }
        });
    }

    private void setupGameSurfaceView() {
        mSurfaceView = new SurfaceView(this);
        mSurfaceView.setFocusable(true);
        mSurfaceView.setFocusableInTouchMode(true);
        mSurfaceView.getHolder().addCallback(this);

        mSurfaceView.setOnCapturedPointerListener(new View.OnCapturedPointerListener() {
            @Override
            public boolean onCapturedPointer(View view, MotionEvent event) {
                return mInputDispatcher != null && mInputDispatcher.forwardMouseEvent(event, true);
            }
        });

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

    @Override
    protected void onStart() {
        super.onStart();
        if (mNativeReady) nativeOnStart();
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (mImmersiveEnabled) enterImmersiveMode();
        if (mNativeReady) nativeOnResume();
    }

    @Override
    protected void onPause() {
        if (mNativeReady) nativeOnPause();
        super.onPause();
    }

    @Override
    protected void onStop() {
        if (mNativeReady) nativeOnStop();
        super.onStop();
    }

    @Override
    protected void onDestroy() {
        if (mBackHandler != null) {
            mBackHandler.cancelActiveToast();
            mBackHandler.unregister();
        }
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
        if (hasFocus && mImmersiveEnabled) enterImmersiveMode();
        if (mNativeReady) nativeOnWindowFocusChanged(hasFocus);
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        dispatchIntentUrl(intent);
    }

    private void dispatchIntentUrl(Intent intent) {
        if (!mNativeReady || intent == null) return;
        Uri data = intent.getData();
        if (data != null) {
            nativeOnDeepLink(data.toString());
        }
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
    public void surfaceRedrawNeeded(SurfaceHolder holder) {}

    // =========================================================================
    // 輸入事件與系統監聽回調
    // =========================================================================
    @Override
    public boolean onTouchEvent(MotionEvent event) {
        if (mInputDispatcher != null && mInputDispatcher.handleTouchEvent(event)) {
            return true;
        }
        return super.onTouchEvent(event);
    }

    @Override
    public boolean onGenericMotionEvent(MotionEvent event) {
        if (mInputDispatcher != null && mInputDispatcher.handleGenericMotionEvent(event)) {
            return true;
        }
        return super.onGenericMotionEvent(event);
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        if (mInputDispatcher != null && mInputDispatcher.handleKeyEvent(event)) {
            return true;
        }
        return super.dispatchKeyEvent(event);
    }

    @Override
    public void onInputDeviceAdded(int deviceId) {
        if (mInputDispatcher != null) mInputDispatcher.notifyInputDeviceChange(deviceId, 1);
    }

    @Override
    public void onInputDeviceRemoved(int deviceId) {
        if (mInputDispatcher != null) mInputDispatcher.notifyInputDeviceChange(deviceId, 2);
    }

    @Override
    public void onInputDeviceChanged(int deviceId) {
        if (mInputDispatcher != null) mInputDispatcher.notifyInputDeviceChange(deviceId, 3);
    }

    @Override
    public void onThermalStatusChanged(int status) {
        if (mNativeReady) nativeOnThermalStatusChanged(status);
    }

    // =========================================================================
    // C++ 呼叫 Java 的平台能力接口（C++ 端快取 jmethodID 呼叫）
    // =========================================================================
    public void setSystemBackInterceptEnabled(final boolean enabled) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (mBackHandler == null) return;
                if (enabled) mBackHandler.register();
                else mBackHandler.unregister();
            }
        });
    }

    public void moveTaskToBackground() {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (mBackHandler != null) mBackHandler.cancelActiveToast();
                moveTaskToBack(true);
            }
        });
    }

    public void finishActivity() {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (mBackHandler != null) mBackHandler.cancelActiveToast();
                finish();
            }
        });
    }

    public void showToast(final String message, final boolean longDuration) {
        if (mBackHandler != null) mBackHandler.showToast(message, longDuration);
    }

    public void enterImmersiveMode() {
        if (mSystemServices != null) mSystemServices.enterImmersiveMode();
    }

    public void setKeepScreenOn(final boolean enabled) {
        if (mSystemServices != null) mSystemServices.setKeepScreenOn(enabled);
    }

    public void setPreferredRefreshRate(final float fps) {
        if (mSystemServices != null) mSystemServices.setPreferredRefreshRate(fps);
    }

    public void setPointerCapture(final boolean capture) {
        if (mSystemServices != null) mSystemServices.setPointerCapture(capture);
    }

    public void setRequestedOrientationMode(final int orientation) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                setRequestedOrientation(orientation);
            }
        });
    }

    public void copyToClipboard(final String label, final String text) {
        if (mSystemServices != null) mSystemServices.copyToClipboard(label, text);
    }

    public String readFromClipboard() {
        return mSystemServices != null ? mSystemServices.readFromClipboard() : "";
    }

    public void showInputDialog(final String title, final String initialText, final boolean numericOnly) {
        if (mSystemServices != null) mSystemServices.showInputDialog(title, initialText, numericOnly);
    }

    public void setMulticastLockEnabled(final boolean enabled) {
        if (mSystemServices != null) mSystemServices.setMulticastLockEnabled(enabled);
    }

    public void vibratePhone(final long durationMs, final int amplitude) {
        if (mSystemServices != null) mSystemServices.vibratePhone(durationMs, amplitude);
    }

    public void vibrateGamepad(final int deviceId, final long durationMs, final int amplitude) {
        if (mSystemServices != null) mSystemServices.vibrateGamepad(deviceId, durationMs, amplitude);
    }

    public void shareText(final String subject, final String text) {
        if (mSystemServices != null) mSystemServices.shareText(subject, text);
    }

    public void openBrowser(final String url) {
        if (mSystemServices != null) mSystemServices.openBrowser(url);
    }

    public String collectDeviceStatusReport() {
        return mSystemServices != null ? mSystemServices.collectDeviceStatusReport() : "";
    }

    public void shareDeviceStatusReport() {
        if (mSystemServices != null) mSystemServices.shareDeviceStatusReport();
    }

    /** 透過 Android 官方 PackageManager API 讀取目前 App 簽章憑證詳細資訊。 */
    public String inspectAppSignatureInfo() {
        return GirigaraSignatureInspector.inspect(this);
    }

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
