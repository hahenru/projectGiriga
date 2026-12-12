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
import android.graphics.Color;
import android.net.Uri;
import android.net.wifi.WifiManager;
import android.os.BatteryManager;
import android.os.Build;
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
import android.view.Surface;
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

import java.util.Arrays;
import java.util.Locale;

/**
 * 負責 Android 系統服務能力：沉浸式視窗、螢幕恆亮、剪貼簿、輸入對話窗、
 * MulticastLock、震動、分享/瀏覽器 Intent、裝置診斷報告與原生輔助 UI。
 */
final class GirigaraSystemServices {

    interface Host {
        boolean isNativeReady();
        boolean isImmersiveEnabled();
        SurfaceView getSurfaceView();
        GirigaraBridgeConfig getConfig();
        void onTextInputResult(boolean committed, String text);
    }

    private static final String TAG = "GirigaraBridge";

    private final Activity mActivity;
    private final Host mHost;
    private WifiManager.MulticastLock mMulticastLock = null;

    GirigaraSystemServices(Activity activity, Host host) {
        mActivity = activity;
        mHost = host;
    }

    void setupProviderUi() {
        ScrollView scroll = new ScrollView(mActivity);
        scroll.setBackgroundColor(Color.WHITE);

        LinearLayout root = new LinearLayout(mActivity);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setGravity(Gravity.CENTER_HORIZONTAL);
        int pad = dpToPx(24);
        root.setPadding(pad, dpToPx(48), pad, pad);

        TextView titleView = new TextView(mActivity);
        titleView.setText(mHost.getConfig().providerVersionText);
        titleView.setTextColor(Color.BLACK);
        titleView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
        titleView.setGravity(Gravity.CENTER);
        root.addView(titleView);

        TextView statusView = new TextView(mActivity);
        statusView.setText(collectDeviceStatusReport());
        statusView.setTextColor(Color.DKGRAY);
        statusView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        statusView.setPadding(0, dpToPx(20), 0, dpToPx(20));
        root.addView(statusView);

        Button shareBtn = new Button(mActivity);
        shareBtn.setText("匯出 / 分享裝置狀態報告");
        shareBtn.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                shareDeviceStatusReport();
            }
        });
        root.addView(shareBtn);

        scroll.addView(root);
        mActivity.setContentView(scroll);
    }

    void showFatalLibraryErrorUi(final String errorMessage) {
        LinearLayout root = new LinearLayout(mActivity);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setGravity(Gravity.CENTER);
        root.setBackgroundColor(Color.rgb(24, 26, 32));
        int pad = dpToPx(24);
        root.setPadding(pad, pad, pad, pad);

        TextView tv = new TextView(mActivity);
        tv.setText(errorMessage);
        tv.setTextColor(Color.WHITE);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        root.addView(tv);

        Button shareBtn = new Button(mActivity);
        shareBtn.setText("分享診斷與裝置資訊");
        shareBtn.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                shareText("Girigara 啟動診斷", errorMessage + "\n\n" + collectDeviceStatusReport());
            }
        });
        root.addView(shareBtn);

        mActivity.setContentView(root);
    }

    private int dpToPx(int dp) {
        return Math.round(TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, dp, mActivity.getResources().getDisplayMetrics()));
    }

    void enterImmersiveMode() {
        mActivity.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (mActivity.getWindow() == null) return;
                mActivity.getWindow().setDecorFitsSystemWindows(false);
                WindowManager.LayoutParams lp = mActivity.getWindow().getAttributes();
                lp.layoutInDisplayCutoutMode =
                        WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
                mActivity.getWindow().setAttributes(lp);

                WindowInsetsController controller = mActivity.getWindow().getInsetsController();
                if (controller != null) {
                    controller.hide(WindowInsets.Type.statusBars() | WindowInsets.Type.navigationBars());
                    controller.setSystemBarsBehavior(
                            WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                }
            }
        });
    }

    void setKeepScreenOn(final boolean enabled) {
        mActivity.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (mActivity.getWindow() == null) return;
                if (enabled) {
                    mActivity.getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                } else {
                    mActivity.getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                }
            }
        });
    }

    void setPreferredRefreshRate(final float fps) {
        mActivity.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                SurfaceView sv = mHost.getSurfaceView();
                if (sv == null) return;
                Surface surface = sv.getHolder().getSurface();
                if (surface != null && surface.isValid()) {
                    surface.setFrameRate(
                            fps,
                            Surface.FRAME_RATE_COMPATIBILITY_DEFAULT,
                            Surface.CHANGE_FRAME_RATE_ONLY_IF_SEAMLESS);
                }
            }
        });
    }

    void setPointerCapture(final boolean capture) {
        mActivity.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                SurfaceView sv = mHost.getSurfaceView();
                if (sv == null) return;
                if (capture) {
                    sv.requestPointerCapture();
                } else {
                    sv.releasePointerCapture();
                }
            }
        });
    }

    void copyToClipboard(final String label, final String text) {
        if (text == null) return;
        mActivity.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                ClipboardManager cm = (ClipboardManager) mActivity.getSystemService(Context.CLIPBOARD_SERVICE);
                if (cm != null) {
                    cm.setPrimaryClip(ClipData.newPlainText(label != null ? label : "Girigara", text));
                }
            }
        });
    }

    String readFromClipboard() {
        ClipboardManager cm = (ClipboardManager) mActivity.getSystemService(Context.CLIPBOARD_SERVICE);
        if (cm == null || !cm.hasPrimaryClip()) return "";
        ClipData clip = cm.getPrimaryClip();
        if (clip == null || clip.getItemCount() == 0) return "";
        CharSequence seq = clip.getItemAt(0).coerceToText(mActivity);
        return seq != null ? seq.toString() : "";
    }

    void showInputDialog(final String title, final String initialText, final boolean numericOnly) {
        mActivity.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                final EditText edit = new EditText(mActivity);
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

                AlertDialog.Builder builder = new AlertDialog.Builder(mActivity);
                builder.setTitle(title != null && !title.isEmpty()
                        ? title
                        : (numericOnly ? "輸入數字" : "輸入文字"));
                builder.setView(edit);
                builder.setPositiveButton("確定", new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface dialog, int which) {
                        if (mHost.isNativeReady()) {
                            mHost.onTextInputResult(true, edit.getText().toString());
                        }
                    }
                });
                builder.setNegativeButton("取消", new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface dialog, int which) {
                        dialog.cancel();
                        if (mHost.isNativeReady()) {
                            mHost.onTextInputResult(false, "");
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
                        if (mHost.isImmersiveEnabled()) {
                            enterImmersiveMode();
                        }
                    }
                });
                dialog.show();
                edit.post(new Runnable() {
                    @Override
                    public void run() {
                        edit.requestFocus();
                        InputMethodManager imm = (InputMethodManager) mActivity.getSystemService(Context.INPUT_METHOD_SERVICE);
                        if (imm != null) {
                            imm.showSoftInput(edit, InputMethodManager.SHOW_IMPLICIT);
                        }
                    }
                });
            }
        });
    }

    void setMulticastLockEnabled(final boolean enabled) {
        mActivity.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                try {
                    if (enabled) {
                        if (mMulticastLock == null) {
                            WifiManager wm = (WifiManager) mActivity.getApplicationContext()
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

    void vibratePhone(final long durationMs, final int amplitude) {
        if (durationMs <= 0) return;
        VibratorManager vm = (VibratorManager) mActivity.getSystemService(Context.VIBRATOR_MANAGER_SERVICE);
        if (vm == null) return;
        Vibrator vibrator = vm.getDefaultVibrator();
        if (vibrator == null || !vibrator.hasVibrator()) return;
        int amp = (amplitude < 1 || amplitude > 255) ? VibrationEffect.DEFAULT_AMPLITUDE : amplitude;
        vibrator.vibrate(VibrationEffect.createOneShot(durationMs, amp));
    }

    void vibrateGamepad(final int deviceId, final long durationMs, final int amplitude) {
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

    void shareText(final String subject, final String text) {
        if (text == null) return;
        mActivity.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                Intent sendIntent = new Intent(Intent.ACTION_SEND);
                sendIntent.setType("text/plain");
                if (subject != null && !subject.isEmpty()) {
                    sendIntent.putExtra(Intent.EXTRA_SUBJECT, subject);
                }
                sendIntent.putExtra(Intent.EXTRA_TEXT, text);
                Intent chooser = Intent.createChooser(sendIntent, subject != null ? subject : "分享");
                mActivity.startActivity(chooser);
            }
        });
    }

    void openBrowser(final String url) {
        if (url == null || url.isEmpty()) return;
        mActivity.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                try {
                    Intent intent = new Intent(Intent.ACTION_VIEW, Uri.parse(url));
                    mActivity.startActivity(intent);
                } catch (Exception e) {
                    Log.w(TAG, "開啟瀏覽器失敗: " + url + " -> " + e.getMessage());
                }
            }
        });
    }

    String collectDeviceStatusReport() {
        GirigaraBridgeConfig cfg = mHost.getConfig();
        StringBuilder sb = new StringBuilder(512);
        sb.append("=== Girigara Android Device Report ===\n");
        sb.append("package=").append(mActivity.getPackageName()).append('\n');
        sb.append("app_mode=").append(cfg.appMode).append('\n');
        sb.append("so_load_policy=").append(cfg.soLoadPolicy).append('\n');
        sb.append("manufacturer=").append(Build.MANUFACTURER).append('\n');
        sb.append("model=").append(Build.MODEL).append('\n');
        sb.append("device=").append(Build.DEVICE).append('\n');
        sb.append("android_release=").append(Build.VERSION.RELEASE).append('\n');
        sb.append("sdk_int=").append(Build.VERSION.SDK_INT).append('\n');
        sb.append("supported_abis=").append(Arrays.toString(Build.SUPPORTED_ABIS)).append('\n');
        sb.append("locale=").append(Locale.getDefault().toLanguageTag()).append('\n');

        DisplayMetrics dm = mActivity.getResources().getDisplayMetrics();
        sb.append("display_px=").append(dm.widthPixels).append('x').append(dm.heightPixels).append('\n');
        sb.append("density_dpi=").append(dm.densityDpi).append('\n');
        Display display = mActivity.getDisplay();
        if (display != null) {
            sb.append("refresh_rate_hz=").append(display.getRefreshRate()).append('\n');
        }

        ActivityManager am = (ActivityManager) mActivity.getSystemService(Context.ACTIVITY_SERVICE);
        if (am != null) {
            ActivityManager.MemoryInfo mi = new ActivityManager.MemoryInfo();
            am.getMemoryInfo(mi);
            sb.append("ram_avail_mb=").append(mi.availMem / (1024L * 1024L)).append('\n');
            sb.append("ram_total_mb=").append(mi.totalMem / (1024L * 1024L)).append('\n');
            sb.append("low_memory=").append(mi.lowMemory).append('\n');
        }

        Intent batteryIntent = mActivity.registerReceiver(null, new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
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

        PowerManager pm = (PowerManager) mActivity.getSystemService(Context.POWER_SERVICE);
        if (pm != null) {
            sb.append("thermal_status=").append(pm.getCurrentThermalStatus()).append('\n');
        }

        return sb.toString();
    }

    void shareDeviceStatusReport() {
        shareText("Girigara 裝置狀態報告 (" + Build.MODEL + ")", collectDeviceStatusReport());
    }
}
