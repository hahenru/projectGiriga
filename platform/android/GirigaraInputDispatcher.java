package com.hahenru.girigara;

import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;

/**
 * 負責多點觸控、滑鼠、實體鍵盤、手把類比軸與輸入裝置熱插拔事件分派。
 */
final class GirigaraInputDispatcher {

    interface Sink {
        boolean isNativeReady();
        boolean isFinishingOrDestroyed();
        boolean isBackInterceptRegistered();
        void onTouchEvent(int deviceId, int pointerId, int action, float x, float y, float pressure);
        void onMouseEvent(int deviceId, int action, int buttonState, float x, float y,
                          float scrollX, float scrollY, boolean relative);
        void onKeyEvent(int deviceId, int keyCode, int action, int metaState, int repeatCount, int unicodeChar);
        void onGamepadAxis(int deviceId, float lx, float ly, float rx, float ry,
                           float lt, float rt, float hatX, float hatY);
        void onInputDeviceChanged(int deviceId, int changeType, int sources, String name);
        void onBackGesture(int phase, float progress, int swipeEdge, float touchX, float touchY);
    }

    private final Sink mSink;

    GirigaraInputDispatcher(Sink sink) {
        mSink = sink;
    }

    boolean handleTouchEvent(MotionEvent event) {
        if (!mSink.isNativeReady()) return false;

        int source = event.getSource();
        if ((source & InputDevice.SOURCE_MOUSE) == InputDevice.SOURCE_MOUSE) {
            return forwardMouseEvent(event, false);
        }

        int deviceId = event.getDeviceId();
        int actionMasked = event.getActionMasked();
        if (actionMasked == MotionEvent.ACTION_MOVE) {
            int count = event.getPointerCount();
            for (int i = 0; i < count; ++i) {
                mSink.onTouchEvent(
                        deviceId,
                        event.getPointerId(i),
                        actionMasked,
                        event.getX(i),
                        event.getY(i),
                        event.getPressure(i));
            }
        } else {
            int idx = event.getActionIndex();
            mSink.onTouchEvent(
                    deviceId,
                    event.getPointerId(idx),
                    actionMasked,
                    event.getX(idx),
                    event.getY(idx),
                    event.getPressure(idx));
        }
        return true;
    }

    boolean handleGenericMotionEvent(MotionEvent event) {
        if (!mSink.isNativeReady()) return false;

        int source = event.getSource();
        if ((source & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK
                && event.getAction() == MotionEvent.ACTION_MOVE) {
            mSink.onGamepadAxis(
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

        return false;
    }

    boolean forwardMouseEvent(MotionEvent event, boolean relative) {
        if (!mSink.isNativeReady()) return false;
        mSink.onMouseEvent(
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

    /**
     * @return true 表示事件已被消耗；false 表示應交由 Activity.super.dispatchKeyEvent 處理。
     */
    boolean handleKeyEvent(KeyEvent event) {
        if (!mSink.isNativeReady()) return false;

        int keyCode = event.getKeyCode();
        if (keyCode == KeyEvent.KEYCODE_VOLUME_UP
                || keyCode == KeyEvent.KEYCODE_VOLUME_DOWN
                || keyCode == KeyEvent.KEYCODE_VOLUME_MUTE) {
            return false;
        }

        if (keyCode == KeyEvent.KEYCODE_BACK) {
            if (mSink.isFinishingOrDestroyed()) {
                return true;
            }
            if (mSink.isBackInterceptRegistered()) {
                return false;
            }
            if (event.getAction() == KeyEvent.ACTION_UP && !event.isCanceled()) {
                mSink.onBackGesture(GirigaraActivity.BACK_PHASE_INVOKED, 1.0f, 0, 0.0f, 0.0f);
            }
            return true;
        }

        mSink.onKeyEvent(
                event.getDeviceId(),
                keyCode,
                event.getAction(),
                event.getMetaState(),
                event.getRepeatCount(),
                event.getUnicodeChar());
        return true;
    }

    void notifyInputDeviceChange(int deviceId, int changeType) {
        if (!mSink.isNativeReady()) return;
        InputDevice dev = InputDevice.getDevice(deviceId);
        int sources = dev != null ? dev.getSources() : 0;
        String name = dev != null && dev.getName() != null ? dev.getName() : "";
        mSink.onInputDeviceChanged(deviceId, changeType, sources, name);
    }
}
