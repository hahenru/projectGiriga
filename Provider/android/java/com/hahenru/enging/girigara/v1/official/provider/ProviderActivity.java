package com.hahenru.enging.girigara.v1.official.provider;

import android.app.Activity;
import android.graphics.Color;
import android.os.Bundle;
import android.util.TypedValue;
import android.view.Gravity;
import android.widget.FrameLayout;
import android.widget.TextView;

public class ProviderActivity extends Activity {
    private static final String ENGINE_VERSION_TEXT = "Project Girigara Engine v0.1.5";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(Color.WHITE);

        TextView versionView = new TextView(this);
        versionView.setText(ENGINE_VERSION_TEXT);
        versionView.setTextColor(Color.BLACK);
        versionView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
        versionView.setSingleLine(true);
        versionView.setGravity(Gravity.CENTER);

        FrameLayout.LayoutParams params = new FrameLayout.LayoutParams(
            FrameLayout.LayoutParams.WRAP_CONTENT,
            FrameLayout.LayoutParams.WRAP_CONTENT,
            Gravity.CENTER
        );
        root.addView(versionView, params);

        setContentView(root);
    }
}
