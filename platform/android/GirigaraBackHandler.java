package com.hahenru.girigara;

import android.app.Activity;
import android.os.Build;
import android.widget.Toast;
import android.window.BackEvent;
import android.window.OnBackAnimationCallback;
import android.window.OnBackInvokedCallback;
import android.window.OnBackInvokedDispatcher;

/**
 * 負責 Android 13~16 預測返回（Predictive Back）攔截與短暫 Toast 提示管理。
 */
final class GirigaraBackHandler {

    interface Listener {
        boolean isNativeReady();
        void onBackGesture(int phase, float progress, int swipeEdge, float touchX, float touchY);
    }

    private final Activity mActivity;
    private final Listener mListener;
    private OnBackInvokedCallback mBackInvokedCallback = null;
    private boolean mBackInterceptRegistered = false;
    private Toast mActiveToast = null;

    GirigaraBackHandler(Activity activity, Listener listener) {
        mActivity = activity;
        mListener = listener;
    }

    boolean isInterceptRegistered() {
        return mBackInterceptRegistered;
    }

    void register() {
        if (mBackInterceptRegistered) return;
        if (mBackInvokedCallback == null) {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE) {
                mBackInvokedCallback = new OnBackAnimationCallback() {
                    @Override
                    public void onBackStarted(BackEvent backEvent) {
                        if (mListener.isNativeReady()) {
                            mListener.onBackGesture(
                                    GirigaraActivity.BACK_PHASE_STARTED,
                                    backEvent.getProgress(),
                                    backEvent.getSwipeEdge(),
                                    backEvent.getTouchX(),
                                    backEvent.getTouchY());
                        }
                    }

                    @Override
                    public void onBackProgressed(BackEvent backEvent) {
                        if (mListener.isNativeReady()) {
                            mListener.onBackGesture(
                                    GirigaraActivity.BACK_PHASE_PROGRESSED,
                                    backEvent.getProgress(),
                                    backEvent.getSwipeEdge(),
                                    backEvent.getTouchX(),
                                    backEvent.getTouchY());
                        }
                    }

                    @Override
                    public void onBackCancelled() {
                        if (mListener.isNativeReady()) {
                            mListener.onBackGesture(GirigaraActivity.BACK_PHASE_CANCELLED, 0.0f, 0, 0.0f, 0.0f);
                        }
                    }

                    @Override
                    public void onBackInvoked() {
                        if (mListener.isNativeReady() && !mActivity.isFinishing() && !mActivity.isDestroyed()) {
                            mListener.onBackGesture(GirigaraActivity.BACK_PHASE_INVOKED, 1.0f, 0, 0.0f, 0.0f);
                        }
                    }
                };
            } else {
                mBackInvokedCallback = new OnBackInvokedCallback() {
                    @Override
                    public void onBackInvoked() {
                        if (mListener.isNativeReady() && !mActivity.isFinishing() && !mActivity.isDestroyed()) {
                            mListener.onBackGesture(GirigaraActivity.BACK_PHASE_INVOKED, 1.0f, 0, 0.0f, 0.0f);
                        }
                    }
                };
            }
        }
        mActivity.getOnBackInvokedDispatcher().registerOnBackInvokedCallback(
                OnBackInvokedDispatcher.PRIORITY_DEFAULT, mBackInvokedCallback);
        mBackInterceptRegistered = true;
    }

    void unregister() {
        if (!mBackInterceptRegistered || mBackInvokedCallback == null) return;
        mActivity.getOnBackInvokedDispatcher().unregisterOnBackInvokedCallback(mBackInvokedCallback);
        mBackInterceptRegistered = false;
    }

    void cancelActiveToast() {
        if (mActiveToast != null) {
            mActiveToast.cancel();
            mActiveToast = null;
        }
    }

    void showToast(final String message, final boolean longDuration) {
        if (message == null || message.isEmpty()) return;
        mActivity.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (mActivity.isFinishing() || mActivity.isDestroyed()) return;
                cancelActiveToast();
                mActiveToast = Toast.makeText(
                        mActivity,
                        message,
                        longDuration ? Toast.LENGTH_LONG : Toast.LENGTH_SHORT
                );
                mActiveToast.show();
            }
        });
    }
}
