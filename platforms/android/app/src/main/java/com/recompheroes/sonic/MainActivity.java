package com.recompheroes.sonic;

import android.app.Activity;
import android.graphics.Color;
import android.graphics.Typeface;
import android.os.Bundle;
import android.util.Log;
import android.view.Gravity;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.TextView;

/**
 * Stub launcher screen. Shows that the APK installed, which disc this recompilation
 * targets and whether the native stub library loaded. Replace with the real launcher
 * when the engine lands on Android.
 */
public class MainActivity extends Activity {

    private static final String TAG = "SonicHeroes";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        boolean nativeAvailable = NativeBridge.isNativeAvailable();
        String nativeStatus = null;
        if (nativeAvailable) {
            try {
                nativeStatus = NativeBridge.nativeStatus();
            } catch (UnsatisfiedLinkError e) {
                // Keep the app usable even if the native entry point is missing.
                nativeAvailable = false;
                Log.w(TAG, "nativeStatus() failed", e);
            }
        } else {
            Log.w(TAG, "heroes_stub native library is not loaded; showing stub screen");
        }

        TextView title = new TextView(this);
        title.setText("Sonic Heroes");
        title.setTextColor(Color.WHITE);
        title.setTextSize(28f);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        title.setGravity(Gravity.CENTER_HORIZONTAL);

        TextView body = new TextView(this);
        body.setText(StubStatus.statusLine(nativeAvailable, nativeStatus));
        body.setTextColor(Color.LTGRAY);
        body.setTextSize(14f);
        body.setTypeface(Typeface.MONOSPACE);
        body.setGravity(Gravity.CENTER);
        body.setPadding(48, 32, 48, 32);

        LinearLayout layout = new LinearLayout(this);
        layout.setOrientation(LinearLayout.VERTICAL);
        layout.setGravity(Gravity.CENTER);
        layout.setBackgroundColor(Color.parseColor("#101820"));
        layout.addView(title);
        layout.addView(body);

        View root = layout;
        setContentView(root);
    }
}
