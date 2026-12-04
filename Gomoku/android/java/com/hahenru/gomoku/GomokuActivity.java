package com.hahenru.gomoku;

import android.app.AlertDialog;
import android.app.NativeActivity;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.DialogInterface;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.text.InputType;
import android.view.WindowManager;
import android.widget.EditText;

public class GomokuActivity extends NativeActivity {
    private volatile String mPendingLaunchUrl = null;
    private volatile String mInputResult = null;
    private volatile boolean mHasInputResult = false;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        captureIntentUrl(getIntent());
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        captureIntentUrl(intent);
    }

    private void captureIntentUrl(Intent intent) {
        if (intent == null) return;
        Uri data = intent.getData();
        if (data != null) {
            mPendingLaunchUrl = data.toString();
        }
    }

    public String consumePendingLaunchUrl() {
        String url = mPendingLaunchUrl;
        mPendingLaunchUrl = null;
        return url;
    }

    public void copyToClipboard(final String text) {
        if (text == null) return;
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                ClipboardManager cm = (ClipboardManager) getSystemService(Context.CLIPBOARD_SERVICE);
                if (cm != null) {
                    cm.setPrimaryClip(ClipData.newPlainText("GomokuRoomUrl", text));
                }
            }
        });
    }

    // 彈出原生「輸入框 + 虛擬鍵盤」對話窗，確保輸入框永遠在鍵盤上方不被遮擋
    public void showInputDialog(final String initialText, final boolean numericOnly) {
        mHasInputResult = false;
        mInputResult = null;
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                final EditText edit = new EditText(GomokuActivity.this);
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

                AlertDialog.Builder builder = new AlertDialog.Builder(GomokuActivity.this);
                builder.setTitle(numericOnly ? "輸入監聽端口 (1024-65535)" : "輸入文字");
                builder.setView(edit);
                builder.setPositiveButton("確定", new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface dialog, int which) {
                        mInputResult = edit.getText().toString();
                        mHasInputResult = true;
                    }
                });
                builder.setNegativeButton("取消", new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface dialog, int which) {
                        dialog.cancel();
                    }
                });

                AlertDialog dialog = builder.create();
                if (dialog.getWindow() != null) {
                    dialog.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE);
                }
                dialog.show();
                edit.requestFocus();
            }
        });
    }

    public String pollInputResult() {
        if (!mHasInputResult) return null;
        mHasInputResult = false;
        String res = mInputResult;
        mInputResult = null;
        return res;
    }
}
